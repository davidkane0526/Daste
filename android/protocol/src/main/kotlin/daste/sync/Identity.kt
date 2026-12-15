package daste.sync

/** Same rules as DK/Core/DeviceIdentity.h. */
fun validWireId(s: String): Boolean =
    s.isNotEmpty() && s.length <= 128 && s.all { it in 'a'..'z' || it in 'A'..'Z' || it in '0'..'9' || it == '-' || it == '_' }

/** Lowercase hex SHA-256 of a full DER certificate. */
fun validPin(pin: String): Boolean = pin.length == 64 && pin.all { it in '0'..'9' || it in 'a'..'f' }

fun validDeviceName(name: String): Boolean {
    val bytes = name.toByteArray(Charsets.UTF_8)
    return bytes.isNotEmpty() && bytes.size <= 128 && bytes.all { (it.toInt() and 0xff) >= 32 && it.toInt() != 127 }
}

data class DeviceIdentity(val id: String, val pin: String) {
    val valid: Boolean get() = validWireId(id) && validPin(pin)
}

/** 128-bit random identifier in lowercase hex, valid as a wire ID. */
fun newWireId(): String {
    val bytes = ByteArray(16)
    secureRandom.nextBytes(bytes)
    return bytes.toHex()
}

fun newSecretHex(): String {
    val bytes = ByteArray(32)
    secureRandom.nextBytes(bytes)
    return bytes.toHex()
}
