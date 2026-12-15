// SPDX-License-Identifier: GPL-3.0-or-later
package rocks.halhadus.s3key
import android.app.PendingIntent
import android.content.*
import android.hardware.usb.*
import android.os.Build
import android.util.Base64
import java.nio.ByteBuffer
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
class UsbTransport(private val context: Context) {
    private val manager = context.getSystemService(Context.USB_SERVICE) as UsbManager
    private var hid: UsbDeviceConnection? = null
    private var card: UsbDeviceConnection? = null
    private var hi: UsbInterface? = null
    private var ci: UsbInterface? = null
    private var input: UsbEndpoint? = null
    private var output: UsbEndpoint? = null
    private var cardIn: UsbEndpoint? = null
    private var cardOut: UsbEndpoint? = null
    private var sequence = 0
    private var hidGeneration: String? = null
    private var cardGeneration: String? = null
    private val attachmentEpoch = java.util.concurrent.atomic.AtomicLong()
    private val attachmentReceiver = object : BroadcastReceiver() { override fun onReceive(context: Context?, intent: Intent?) { val usb = intent?.getParcelableExtra<UsbDevice>(UsbManager.EXTRA_DEVICE); if (usb != null && usb.vendorId == 0xcafe && usb.productId == 0x2876) attachmentEpoch.incrementAndGet() } }
    init { val filter = IntentFilter().apply { addAction(UsbManager.ACTION_USB_DEVICE_ATTACHED); addAction(UsbManager.ACTION_USB_DEVICE_DETACHED) }; if (Build.VERSION.SDK_INT >= 33) context.registerReceiver(attachmentReceiver, filter, Context.RECEIVER_EXPORTED) else context.registerReceiver(attachmentReceiver, filter) }
    private fun generation(device: UsbDevice): String = "${device.deviceName}:${device.deviceId}:${attachmentEpoch.get()}"
    fun identity(): Map<String, String> { val device = device(); return mapOf("path" to device.deviceName, "name" to "S3Key", "generation" to generation(device)) }
    private fun verify(device: UsbDevice, path: String?, expected: String?) { check((path == null || path == device.deviceName) && (expected == null || expected == generation(device))) { "S3Key changed; select the connected device again" } }
    private fun verifyOpen(expected: String?) { check(expected != null && generation(device()) == expected) { "S3Key changed during USB operation" } }
    fun close() { try { closeHid(); closeCard() } finally { context.unregisterReceiver(attachmentReceiver) } }
    private fun device(): UsbDevice {
        val devices = manager.deviceList.values.filter { it.vendorId == 0xcafe && it.productId == 0x2876 }
        check(devices.size == 1) { "Connect one S3Key USB device" }; return devices.single()
    }
    fun deviceName(): String = device().deviceName
    private fun permitted(path: String?, expected: String?): UsbDevice {
        val device = device(); verify(device, path, expected); val selected = generation(device)
        if (!manager.hasPermission(device)) {
            val latch = CountDownLatch(1); val action = "rocks.halhadus.s3key.USB_PERMISSION"
            val receiver = object : BroadcastReceiver() { override fun onReceive(context: Context?, intent: Intent?) { if (intent?.action == action) latch.countDown() } }
            if (Build.VERSION.SDK_INT >= 33) context.registerReceiver(receiver, IntentFilter(action), Context.RECEIVER_NOT_EXPORTED) else context.registerReceiver(receiver, IntentFilter(action))
            try { manager.requestPermission(device, PendingIntent.getBroadcast(context, 0, Intent(action).setPackage(context.packageName), PendingIntent.FLAG_IMMUTABLE)); check(latch.await(45, TimeUnit.SECONDS) && manager.hasPermission(device)) { "USB permission was not granted" } } finally { context.unregisterReceiver(receiver) }
        }
        verify(device(), path, selected); return device
    }
    private fun intf(device: UsbDevice, kind: Int): UsbInterface = (0 until device.interfaceCount).map { device.getInterface(it) }.firstOrNull { it.interfaceClass == kind } ?: error("USB interface is unavailable")
    private fun endpoint(intf: UsbInterface, direction: Int, type: Int): UsbEndpoint = (0 until intf.endpointCount).map { intf.getEndpoint(it) }.firstOrNull { it.direction == direction && it.type == type } ?: error("USB endpoint is unavailable")
    fun openHid(path: String?, expected: String?) {
        closeHid(); val device = permitted(path, expected); val selected = generation(device); val intf = intf(device, UsbConstants.USB_CLASS_HID); val connection = manager.openDevice(device) ?: error("Cannot open USB device")
        try { check(connection.claimInterface(intf, true)); input = endpoint(intf, UsbConstants.USB_DIR_IN, UsbConstants.USB_ENDPOINT_XFER_INT); output = endpoint(intf, UsbConstants.USB_DIR_OUT, UsbConstants.USB_ENDPOINT_XFER_INT); verifyOpen(selected); hi = intf; hid = connection; hidGeneration = selected } catch (e: Exception) { connection.close(); throw e }
    }
    fun readHid(timeoutMs: Int): String {
        verifyOpen(hidGeneration); val connection = hid ?: error("HID is closed"); val request = UsbRequest(); val data = ByteBuffer.allocate(64)
        try { check(request.initialize(connection, input ?: error("HID input is unavailable"))); check(request.queue(data)); check(connection.requestWait(timeoutMs.coerceIn(1, 35000).toLong()) === request && data.position() == 64) { "HID read timed out" }; verifyOpen(hidGeneration); return Base64.encodeToString(data.array(), Base64.NO_WRAP) } finally { request.close(); data.array().fill(0) }
    }
    fun writeHid(encoded: String) {
        verifyOpen(hidGeneration); val data = Base64.decode(encoded, Base64.DEFAULT); check(data.size == 64); val connection = hid ?: error("HID is closed"); val request = UsbRequest()
        try { check(request.initialize(connection, output ?: error("HID output is unavailable"))); val buffer = ByteBuffer.wrap(data); check(request.queue(buffer)); check(connection.requestWait(5000) === request && buffer.position() == 64) { "HID write timed out" }; verifyOpen(hidGeneration) } finally { request.close(); data.fill(0) }
    }
    fun closeHid() { hid?.let { connection -> hi?.let { connection.releaseInterface(it) }; connection.close() }; hid = null; hidGeneration = null; hi = null; input = null; output = null }
    fun openCard(path: String?, expected: String?) {
        closeCard(); val device = permitted(path, expected); val selected = generation(device); val intf = intf(device, 11); val connection = manager.openDevice(device) ?: error("Cannot open USB device")
        try { check(connection.claimInterface(intf, true)); cardIn = endpoint(intf, UsbConstants.USB_DIR_IN, UsbConstants.USB_ENDPOINT_XFER_BULK); cardOut = endpoint(intf, UsbConstants.USB_DIR_OUT, UsbConstants.USB_ENDPOINT_XFER_BULK); verifyOpen(selected); ci = intf; card = connection; cardGeneration = selected; exchange(0x62, byteArrayOf()) } catch (e: Exception) { closeCard(); connection.close(); throw e }
    }
    private fun exchange(kind: Int, data: ByteArray): ByteArray {
        verifyOpen(cardGeneration); check(data.size <= 8201); val connection = card ?: error("Card is closed"); val seq = sequence++ and 255; val frame = ByteArray(10 + data.size); frame[0] = kind.toByte(); for (i in 0..3) frame[1+i] = (data.size ushr (8*i)).toByte(); frame[6] = seq.toByte(); data.copyInto(frame, 10)
        check(connection.bulkTransfer(cardOut ?: error("CCID output is unavailable"), frame, frame.size, 5000) == frame.size) { "CCID write failed" }; val deadline = System.nanoTime() + TimeUnit.SECONDS.toNanos(60)
        while (System.nanoTime() < deadline) {
            val bytes = java.io.ByteArrayOutputStream(); var length = -1
            do {
                check(System.nanoTime() < deadline) { "CCID read timed out" }
                val block = ByteArray(8256); val count = connection.bulkTransfer(cardIn ?: error("CCID input is unavailable"), block, block.size, 1000)
                if (count < 0) { check(System.nanoTime() < deadline) { "CCID read timed out" }; continue }
                bytes.write(block, 0, count); val all = bytes.toByteArray()
                if (all.size >= 10) { length = (0..3).sumOf { (all[1+it].toInt() and 255) shl (8*it) }; check(length in 0..8194 && all.size <= length + 10) { "Invalid CCID length" } }
            } while (length < 0 || bytes.size() < length + 10)
            val response = bytes.toByteArray(); check((response[0].toInt() and 255) == 0x80 && response[5].toInt() == 0 && (response[6].toInt() and 255) == seq) { "Invalid CCID response" }
            val status = response[7].toInt() and 0xc0
            if (status == 0x80) continue
            check(status == 0 && (response[7].toInt() and 3) == 0) { "Card command failed" }; verifyOpen(cardGeneration); return response.copyOfRange(10, response.size)
        }
        error("CCID command timed out")
    }
    fun transmit(encoded: String): String = Base64.encodeToString(exchange(0x6f, Base64.decode(encoded, Base64.DEFAULT)), Base64.NO_WRAP)
    fun closeCard() { card?.let { connection -> ci?.let { connection.releaseInterface(it) }; connection.close() }; card = null; cardGeneration = null; ci = null; cardIn = null; cardOut = null }
}
