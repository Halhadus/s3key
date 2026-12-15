// SPDX-License-Identifier: GPL-3.0-or-later
package rocks.halhadus.s3key
import android.app.PendingIntent
import android.app.assist.AssistStructure
import android.content.Intent
import android.os.CancellationSignal
import android.service.autofill.*
import android.view.autofill.AutofillId
import android.widget.RemoteViews
import java.net.IDN
import java.util.concurrent.atomic.AtomicInteger
class VaultAutofillService : AutofillService() {
    companion object {
        private val requests = AtomicInteger()
    }
    override fun onFillRequest(request: FillRequest, cancellation: CancellationSignal, callback: FillCallback) {
        val structure = request.fillContexts.last().structure
        data class Field(val id: AutofillId, val role: String, val domain: String?, val scheme: String?, val group: String, val focused: Boolean)
        val fields = arrayListOf<Field>()
        val app = structure.activityComponent.packageName
        val browser = app in setOf("org.mozilla.firefox", "org.mozilla.firefox_beta", "org.mozilla.fenix", "org.mozilla.focus", "com.android.chrome", "com.chrome.beta", "com.brave.browser", "com.microsoft.emmx")
        fun walk(node: AssistStructure.ViewNode, parentDomain: String?, parentScheme: String?, path: String, parentGroup: String) {
            val group = if (node.htmlInfo?.tag.equals("form", ignoreCase = true)) path else parentGroup
            val domain = node.webDomain ?: parentDomain; val scheme = node.webScheme ?: parentScheme
            val hints = node.autofillHints?.toSet() ?: emptySet(); val input = node.inputType and 0xfff
            val role = when {
                hints.contains("password") || input == 0x81 || input == 0xe1 || input == 0x91 -> "password"
                hints.contains("username") || hints.contains("emailAddress") || input == 0x21 -> "username"
                hints.contains("smsOTPCode") || hints.contains("oneTimeCode") -> "totp"
                else -> null
            }
            if (role != null && node.autofillId != null) fields.add(Field(node.autofillId!!, role, domain, scheme, group, node.isFocused))
            for (i in 0 until node.childCount) walk(node.getChildAt(i), domain, scheme, "$path/$i", group)
        }
        for (i in 0 until structure.windowNodeCount) { walk(structure.getWindowNodeAt(i).rootViewNode, null, null, "$i", "$i") }
        val focused = fields.filter { it.focused }.map { it.group }.distinct(); val groups = fields.groupBy { it.group }
        val selected = if (focused.size == 1) groups[focused.single()] else if (focused.isEmpty() && groups.size == 1) groups.values.single() else null
        // If the provider does not expose form boundaries, never fill several competing fields of one role.
        if (cancellation.isCanceled || selected.isNullOrEmpty() || selected.map { it.role }.distinct().size != selected.size || app == packageName) { callback.onSuccess(null); return }
        val domains = hashSetOf<String>(); if (browser) { try { for (field in selected) { if (field.domain == null || field.scheme != "https") { callback.onSuccess(null); return }; domains.add(IDN.toASCII(field.domain).lowercase()) } } catch (_: Exception) { callback.onSuccess(null); return }; if (domains.size != 1) { callback.onSuccess(null); return } }
        val ids = ArrayList(selected.map { it.id }); val roles = ArrayList(selected.map { it.role })
        val intent = Intent(this, AutofillActivity::class.java).apply { putExtra("s3key_autofill", true); putExtra("s3key_request_id", java.util.UUID.randomUUID().toString()); putExtra("s3key_origin", if (browser) "https://${domains.single()}" else "androidapp://$app"); putParcelableArrayListExtra("s3key_ids", ids); putStringArrayListExtra("s3key_roles", roles) }
        val sender = PendingIntent.getActivity(this, requests.incrementAndGet(), intent, PendingIntent.FLAG_CANCEL_CURRENT or PendingIntent.FLAG_MUTABLE).intentSender
        val presentation = RemoteViews(packageName, android.R.layout.simple_list_item_1).apply { setTextViewText(android.R.id.text1, "Choose S3Key login") }
        val dataset = Dataset.Builder(presentation).setAuthentication(sender)
        ids.forEach { dataset.setValue(it, null) }
        callback.onSuccess(FillResponse.Builder().addDataset(dataset.build()).build())
    }
    override fun onSaveRequest(request: SaveRequest, callback: SaveCallback) { callback.onSuccess() }
}
