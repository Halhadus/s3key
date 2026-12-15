// SPDX-License-Identifier: GPL-3.0-or-later
package rocks.halhadus.s3key
import android.app.Activity
import android.content.Intent
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.service.autofill.Dataset
import android.view.WindowManager
import android.view.autofill.AutofillId
import android.view.autofill.AutofillManager
import android.view.autofill.AutofillValue
import android.widget.RemoteViews

class AutofillActivity : Activity() {
    private val handler = Handler(Looper.getMainLooper())
    private val expire = Runnable { cancel() }
    private var delivered = false
    private var completed = false
    private val requestId by lazy { intent.getStringExtra("s3key_request_id") }
    private val origin by lazy { intent.getStringExtra("s3key_origin") }
    private val ids by lazy { intent.getParcelableArrayListExtra<AutofillId>("s3key_ids") ?: arrayListOf() }
    private val roles by lazy { intent.getStringArrayListExtra("s3key_roles") ?: arrayListOf() }
    companion object {
        // Accessed exclusively on the Android main thread. The proxy owns the result, not a second Flutter engine.
        private var active: AutofillActivity? = null
        fun request(): Map<String, String>? { val current = active ?: return null; if (current.delivered || current.completed) return null; current.delivered = true; return mapOf("id" to current.requestId!!, "origin" to current.origin!!) }
        fun isActive(id: String?): Boolean = id != null && active?.requestId == id && active?.completed == false
        fun answer(values: Map<*, *>?): Boolean { val current = active ?: return false; if (values == null || values["id"] != current.requestId || current.completed) return false; if (values["cancel"] == true) { current.cancel(); return true }; if (values["origin"] != current.origin) return false; return current.complete(values) }
        fun cancelActive() { active?.cancel() }
    }
    override fun onCreate(state: Bundle?) { super.onCreate(state); window.addFlags(WindowManager.LayoutParams.FLAG_SECURE); if (state != null || !intent.getBooleanExtra("s3key_autofill", false) || requestId.isNullOrEmpty() || origin.isNullOrEmpty() || ids.isEmpty() || ids.size != roles.size || active != null) { cancel(); return }; active = this; handler.postDelayed(expire, 180000); try { startActivity(Intent(this, MainActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) } catch (error: Exception) { android.util.Log.e("S3Key", "Autofill activation failed", error); cancel() } }
    private fun complete(values: Map<*, *>): Boolean { try { val presentation = RemoteViews(packageName, android.R.layout.simple_list_item_1).apply { setTextViewText(android.R.id.text1, "S3Key") }; val builder = Dataset.Builder(presentation); var count = 0; ids.forEachIndexed { i, id -> val value = values[roles[i]]; if (value is String) { builder.setValue(id, AutofillValue.forText(value)); count++ } }; if (count == 0) { cancel(); return true }; setResult(RESULT_OK, Intent().putExtra(AutofillManager.EXTRA_AUTHENTICATION_RESULT, builder.build())); completed = true; handler.removeCallbacks(expire); if (active === this) active = null; finish(); return true } catch (error: Exception) { android.util.Log.e("S3Key", "Autofill result failed", error); cancel(); return false } }
    private fun cancel() { if (completed) return; completed = true; handler.removeCallbacks(expire); if (active === this) active = null; setResult(RESULT_CANCELED); finish() }
    override fun onDestroy() { handler.removeCallbacks(expire); if (active === this) active = null; super.onDestroy() }
}
