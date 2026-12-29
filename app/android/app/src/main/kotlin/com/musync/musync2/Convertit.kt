package com.musync.musync2

import android.media.MediaCodec
import android.media.MediaExtractor
import android.media.MediaFormat
import java.io.File
import java.io.RandomAccessFile
import java.nio.ByteBuffer
import java.nio.ByteOrder

/** M4A, AAC, OPUS -> WAV, avec les décodeurs du téléphone. Les autres appareils n'ont ainsi rien à savoir de ces formats. */
fun convertit(source: String, but: String) {
    val lecteur = MediaExtractor()
    var codec: MediaCodec? = null
    val essai = File("$but.tmp")
    try {
        lecteur.setDataSource(source)
        val piste = (0 until lecteur.trackCount).first { lecteur.getTrackFormat(it).getString(MediaFormat.KEY_MIME)!!.startsWith("audio/") }
        val f = lecteur.getTrackFormat(piste)
        lecteur.selectTrack(piste)
        codec = MediaCodec.createDecoderByType(f.getString(MediaFormat.KEY_MIME)!!).apply { configure(f, null, null, 0); start() }
        var hz = f.getInteger(MediaFormat.KEY_SAMPLE_RATE); var voies = f.getInteger(MediaFormat.KEY_CHANNEL_COUNT)
        var octets = 0L
        RandomAccessFile(essai, "rw").use { o ->
            o.setLength(0); o.write(ByteArray(44))
            val info = MediaCodec.BufferInfo(); var tout = false; var fini = false
            while (!fini) {
                if (!tout) {
                    val i = codec.dequeueInputBuffer(5000)
                    if (i >= 0) {
                        val n = lecteur.readSampleData(codec.getInputBuffer(i)!!, 0)
                        if (n < 0) { codec.queueInputBuffer(i, 0, 0, 0, MediaCodec.BUFFER_FLAG_END_OF_STREAM); tout = true }
                        else { codec.queueInputBuffer(i, 0, n, lecteur.sampleTime, 0); lecteur.advance() }
                    }
                }
                val s = codec.dequeueOutputBuffer(info, 5000)
                if (s == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED) { hz = codec.outputFormat.getInteger(MediaFormat.KEY_SAMPLE_RATE); voies = codec.outputFormat.getInteger(MediaFormat.KEY_CHANNEL_COUNT) }
                else if (s >= 0) {
                    val b = ByteArray(info.size); codec.getOutputBuffer(s)!!.apply { position(info.offset); get(b) }
                    o.write(b); octets += b.size
                    codec.releaseOutputBuffer(s, false)
                    if (octets > 99_000_000) throw IllegalStateException("trop long")
                    fini = info.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM != 0
                }
            }
            val e = ByteBuffer.allocate(44).order(ByteOrder.LITTLE_ENDIAN)
            e.put("RIFF".toByteArray()).putInt((36 + octets).toInt()).put("WAVEfmt ".toByteArray()).putInt(16).putShort(1).putShort(voies.toShort())
                .putInt(hz).putInt(hz * voies * 2).putShort((voies * 2).toShort()).putShort(16).put("data".toByteArray()).putInt(octets.toInt())
            o.seek(0); o.write(e.array())
        }
        if (octets == 0L || !essai.renameTo(File(but))) throw IllegalStateException("vide")
    } finally {
        essai.delete(); codec?.release(); lecteur.release()
    }
}
