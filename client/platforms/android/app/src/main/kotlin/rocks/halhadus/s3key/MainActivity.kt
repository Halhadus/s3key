// SPDX-License-Identifier: GPL-3.0-or-later
package rocks.halhadus.s3key
import android.app.Activity
import android.content.Intent
import android.content.ClipboardManager
import android.content.ClipData
import android.os.Handler
import android.os.Looper
import android.os.Build
import android.os.PersistableBundle
import android.os.Bundle
import android.provider.Settings
import android.net.Uri
import android.util.Base64
import android.view.WindowManager
import io.flutter.embedding.android.FlutterActivity
import io.flutter.embedding.engine.FlutterEngine
import io.flutter.plugin.common.MethodChannel
import java.util.concurrent.Executors
import javax.crypto.SecretKeyFactory
import javax.crypto.spec.PBEKeySpec
open class MainActivity : FlutterActivity() {
    private val executor = Executors.newSingleThreadExecutor()
    private val usbDelegate = lazy { UsbTransport(applicationContext) }; private val usb by usbDelegate
    private var saveResult: MethodChannel.Result? = null
    private var chooseResult: MethodChannel.Result? = null
    private var chosenUri: Uri? = null
    private var saveData: ByteArray? = null
    private val clipboardHandler = Handler(Looper.getMainLooper())
    private var clipboardOwner: String? = null
    private val clipboardExpiry = Runnable { clearClipboard() }
    private fun clearClipboard() { clipboardHandler.removeCallbacks(clipboardExpiry); val manager = getSystemService(CLIPBOARD_SERVICE) as ClipboardManager; val owner = clipboardOwner; clipboardOwner = null; if (owner != null && manager.primaryClip?.description?.label?.toString() == owner) { if (Build.VERSION.SDK_INT >= 28) manager.clearPrimaryClip() else manager.setPrimaryClip(ClipData.newPlainText("", "")) } }
    override fun onCreate(state: Bundle?) { super.onCreate(state); window.addFlags(WindowManager.LayoutParams.FLAG_SECURE) }
    override fun onNewIntent(value: Intent) { super.onNewIntent(value); setIntent(value) }
    override fun configureFlutterEngine(engine: FlutterEngine) {
        super.configureFlutterEngine(engine)
        MethodChannel(engine.dartExecutor.binaryMessenger, "rocks.halhadus.s3key/backend").setMethodCallHandler { call, result ->
            when (call.method) {
                "clipboardCopy" -> { val p = call.arguments as Map<*, *>; val delay = (p["milliseconds"] as Number).toLong(); require(delay in 1000..300000); val marker = "S3Key-${java.util.UUID.randomUUID()}"; val clip = ClipData.newPlainText(marker, p["text"] as String); clip.description.extras = PersistableBundle().apply { putBoolean("android.content.extra.IS_SENSITIVE", true) }; clipboardHandler.removeCallbacks(clipboardExpiry); clipboardOwner = marker; (getSystemService(CLIPBOARD_SERVICE) as ClipboardManager).setPrimaryClip(clip); clipboardHandler.postDelayed(clipboardExpiry, delay); result.success(null) }
                "clipboardClear" -> { clearClipboard(); result.success(null) }
                "pbkdf2" -> executor.execute {
                    try { val p = call.arguments as Map<*, *>; val password = (p["password"] as String).toCharArray(); val salt = p["salt"] as ByteArray; val rounds = p["rounds"] as Int; val size = p["length"] as Int; val hash = mapOf("sha1" to "SHA1", "sha256" to "SHA256", "sha384" to "SHA384", "sha512" to "SHA512")[p["algorithm"]] ?: throw IllegalArgumentException("Unsupported password hash")
                        require(rounds in 1..10000000 && size in 1..64 && password.size <= 1024 && salt.size <= 1024)
                        val spec = PBEKeySpec(password, salt, rounds, size * 8); password.fill('\u0000')
                        try { val derived = SecretKeyFactory.getInstance("PBKDF2WithHmac$hash").generateSecret(spec).encoded; runOnUiThread { result.success(derived); derived.fill(0) } } finally { spec.clearPassword(); salt.fill(0) }
                    } catch (e: Exception) { runOnUiThread { result.error("CRYPTO", e.message, null) } }
                }
                "deviceName", "deviceIdentity", "openHid", "closeHid", "readHid", "writeHid", "openCard", "closeCard", "transmit" -> executor.execute {
                    try {
                        val p = call.arguments as? Map<*, *> ?: emptyMap<Any, Any>()
                        val reply: Any? = when (call.method) {
                            "deviceName" -> usb.deviceName()
                            "deviceIdentity" -> usb.identity()
                            "openHid" -> { usb.openHid(p["path"] as? String, p["generation"] as? String); null }
                            "closeHid" -> { usb.closeHid(); null }
                            "readHid" -> usb.readHid((p["timeout_ms"] as? Number)?.toInt() ?: 35000)
                            "writeHid" -> { usb.writeHid(p["data"] as String); null }
                            "openCard" -> { usb.openCard(p["path"] as? String, p["generation"] as? String); null }
                            "closeCard" -> { usb.closeCard(); null }
                            "transmit" -> usb.transmit(p["data"] as String)
                            else -> null
                        }
                        runOnUiThread { result.success(reply) }
                    } catch (e: Exception) { runOnUiThread { result.error("DEVICE", e.message, null) } }
                }
                "save" -> {
                    if (saveResult != null || chooseResult != null) { result.error("BUSY", "A save dialog is already open", null) } else {
                        val p = call.arguments as Map<*, *>; saveData = Base64.decode(p["data"] as String, Base64.DEFAULT); saveResult = result
                        try { startActivityForResult(Intent(Intent.ACTION_CREATE_DOCUMENT).apply { addCategory(Intent.CATEGORY_OPENABLE); type = p["mime"] as String; putExtra(Intent.EXTRA_TITLE, p["name"] as String) }, 301) } catch (e: Exception) { saveData?.fill(0); saveData = null; saveResult = null; result.error("SAVE", e.message, null) }
                    }
                }
                "chooseSave" -> {
                    if (saveResult != null || chooseResult != null) result.error("BUSY", "A save dialog is already open", null) else {
                        chosenUri = null; chooseResult = result; val p = call.arguments as Map<*, *>
                        try { startActivityForResult(Intent(Intent.ACTION_CREATE_DOCUMENT).apply { addCategory(Intent.CATEGORY_OPENABLE); type = "application/octet-stream"; putExtra(Intent.EXTRA_TITLE, p["name"] as String) }, 302) } catch (e: Exception) { chooseResult = null; result.error("SAVE", e.message, null) }
                    }
                }
                "saveChosen" -> {
                    val p = call.arguments as Map<*, *>; val uri = chosenUri; chosenUri = null
                    if (uri == null || uri.toString() != p["uri"]) result.error("SAVE", "Save destination is unavailable", null) else {
                        val bytes = Base64.decode(p["data"] as String, Base64.DEFAULT)
                        writeExport(uri, bytes, result)
                    }
                }
                "autofillSettings" -> { startActivity(Intent(Settings.ACTION_REQUEST_SET_AUTOFILL_SERVICE, Uri.parse("package:$packageName"))); result.success(null) }
                "autofillRequest" -> result.success(AutofillActivity.request())
                "autofillActive" -> result.success(AutofillActivity.isActive((call.arguments as? Map<*, *>)?.get("id") as? String))
                "autofillAnswer" -> { val accepted = AutofillActivity.answer(call.arguments as? Map<*, *>); result.success(accepted); if (accepted) moveTaskToBack(true) }
                else -> result.notImplemented()
            }
        }
    }
    private fun writeExport(uri: Uri, bytes: ByteArray, result: MethodChannel.Result) {
        try { executor.execute { try { contentResolver.openOutputStream(uri, "w")!!.use { it.write(bytes) }; runOnUiThread { result.success(true) } } catch (e: Exception) { runOnUiThread { result.error("SAVE", e.message, null) } } finally { bytes.fill(0) } } } catch (e: Exception) { bytes.fill(0); result.error("SAVE", e.message, null) }
    }
    override fun onActivityResult(request: Int, code: Int, data: Intent?) {
        if (request == 301) {
            val result = saveResult; val bytes = saveData; saveResult = null; saveData = null
            val uri = data?.data; if (code == Activity.RESULT_OK && uri != null && bytes != null && result != null) writeExport(uri, bytes, result) else { bytes?.fill(0); result?.success(false) }
        } else if (request == 302) {
            val result = chooseResult; chooseResult = null; chosenUri = if (code == Activity.RESULT_OK) data?.data else null; result?.success(chosenUri?.toString())
        } else super.onActivityResult(request, code, data)
    }
    override fun onPause() { clearClipboard(); super.onPause() }
    override fun onDestroy() { clearClipboard(); saveData?.fill(0); saveData = null; saveResult?.success(false); saveResult = null; chooseResult?.success(null); chooseResult = null; chosenUri = null; AutofillActivity.cancelActive(); executor.execute { if (usbDelegate.isInitialized()) usb.close() }; executor.shutdown(); super.onDestroy() }
}
