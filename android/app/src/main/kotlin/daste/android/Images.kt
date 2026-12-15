package daste.android

import android.content.ContentResolver
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.net.Uri
import daste.sync.Clip
import java.io.ByteArrayOutputStream

/** Turns any image the phone can decode into a PNG that Windows accepts (≤ 8 MiB). */
object Images {
    private const val MAX_SOURCE = 64L * 1024 * 1024

    fun pngFrom(resolver: ContentResolver, uri: Uri): ByteArray? {
        val raw = resolver.openInputStream(uri)?.use { input ->
            val out = ByteArrayOutputStream()
            val buf = ByteArray(64 * 1024)
            var total = 0L
            while (true) {
                val n = input.read(buf)
                if (n < 0) break
                total += n
                if (total > MAX_SOURCE) return null
                out.write(buf, 0, n)
            }
            out.toByteArray()
        } ?: return null
        if (Clip.looksLikePng(raw) && raw.size <= Clip.AUTO_IMAGE_LIMIT) return raw
        return encode(raw)
    }

    private fun encode(raw: ByteArray): ByteArray? {
        val bounds = BitmapFactory.Options().apply { inJustDecodeBounds = true }
        BitmapFactory.decodeByteArray(raw, 0, raw.size, bounds)
        if (bounds.outWidth <= 0 || bounds.outHeight <= 0) return null
        // Start at a size that fits in memory, then halve until the PNG is small enough.
        var sample = 1
        while (bounds.outWidth / sample > 4096 || bounds.outHeight / sample > 4096) sample *= 2
        while (sample <= 64) {
            val bitmap = BitmapFactory.decodeByteArray(raw, 0, raw.size, BitmapFactory.Options().apply { inSampleSize = sample }) ?: return null
            val png = ByteArrayOutputStream().use { out -> bitmap.compress(Bitmap.CompressFormat.PNG, 100, out); out.toByteArray() }
            bitmap.recycle()
            if (png.size <= Clip.AUTO_IMAGE_LIMIT) return png
            sample *= 2
        }
        return null
    }
}
