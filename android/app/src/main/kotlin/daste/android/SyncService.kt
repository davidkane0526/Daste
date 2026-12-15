package daste.android

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import android.net.ConnectivityManager
import android.net.Network
import android.os.Build
import android.os.IBinder
import androidx.core.app.NotificationCompat
import androidx.core.app.ServiceCompat
import androidx.core.content.ContextCompat
import daste.sync.Backoff
import daste.sync.Channel
import daste.sync.Connector
import daste.sync.LiveSession
import daste.sync.SessionEvents
import java.io.IOException
import java.net.ConnectException
import java.net.SocketTimeoutException
import java.net.UnknownHostException
import javax.net.ssl.SSLException
import kotlin.concurrent.withLock

/**
 * Keeps the LIVE session to the paired PC open while sync is on. The phone
 * always dials out (relay first, then the direct address), like a Windows
 * connector, and retries with a growing delay when the PC is away.
 */
class SyncService : Service() {
    private val app get() = application as DasteApp
    @Volatile private var running = false
    private var worker: Thread? = null
    private val lock = java.util.concurrent.locks.ReentrantLock()
    private val signal = lock.newCondition()
    private var woken = false
    @Volatile private var current: Channel? = null
    private val backoff = Backoff(2_000, 60_000)
    private var networkCallback: ConnectivityManager.NetworkCallback? = null

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onCreate() {
        super.onCreate()
        createChannel(this)
        val cm = getSystemService(ConnectivityManager::class.java)
        networkCallback = object : ConnectivityManager.NetworkCallback() {
            override fun onAvailable(network: Network) { lock.withLock { backoff.reset() }; wake() }
        }.also { cm.registerDefaultNetworkCallback(it) }
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        ServiceCompat.startForeground(this, NOTIFICATION_ID, notification(app.status.value),
            if (Build.VERSION.SDK_INT >= 34) ServiceInfo.FOREGROUND_SERVICE_TYPE_SPECIAL_USE else 0)
        if (app.settings.peer() == null || !app.settings.syncEnabled) { stop(); return START_NOT_STICKY }
        if (intent?.action == ACTION_RECONNECT) current?.let { runCatching { it.socket.close() } }
        if (worker?.isAlive != true) {
            running = true
            worker = Thread(::loop, "daste-sync").apply { isDaemon = true; start() }
        }
        wake()
        return START_STICKY
    }

    override fun onDestroy() {
        running = false
        wake()
        current?.let { runCatching { it.socket.close() } }
        networkCallback?.let { runCatching { getSystemService(ConnectivityManager::class.java).unregisterNetworkCallback(it) } }
        super.onDestroy()
    }

    private fun stop() {
        running = false
        wake()
        ServiceCompat.stopForeground(this, ServiceCompat.STOP_FOREGROUND_REMOVE)
        stopSelf()
    }

    private fun wake() = lock.withLock { woken = true; signal.signalAll() }

    /** Sleeps up to [millis], returning early on [wake]. */
    private fun nap(millis: Long): Boolean {
        lock.withLock {
            val until = System.currentTimeMillis() + millis
            while (!woken && running) {
                val left = until - System.currentTimeMillis()
                if (left <= 0) break
                signal.await(left, java.util.concurrent.TimeUnit.MILLISECONDS)
            }
            woken = false
        }
        return running
    }

    private fun publish(s: SyncStatus) {
        if (s == app.status.value) return
        app.setStatus(s)
        if (running) getSystemService(NotificationManager::class.java).notify(NOTIFICATION_ID, notification(s))
    }

    private fun loop() {
        val (local, credential) = try { app.identity.load() } catch (e: Exception) {
            publish(SyncStatus(Phase.RETRYING, problem = getString(R.string.problem_keystore))); return
        }
        app.store.localId = local.id
        var lastContact = app.status.value.lastContact
        while (running) {
            val peer = app.settings.peer()
            if (peer == null || !app.settings.syncEnabled) {
                publish(SyncStatus(if (peer == null) Phase.NOT_PAIRED else Phase.OFF)); break
            }
            publish(SyncStatus(Phase.CONNECTING, problem = app.status.value.problem, lastContact = lastContact))
            try {
                val opened = Connector(credential, local, peer.identity).open(peer.route, 10_000)
                current = opened.channel
                val events = object : SessionEvents {
                    override fun online() {
                        lock.withLock { backoff.reset() }
                        lastContact = System.currentTimeMillis()
                        publish(SyncStatus(Phase.ONLINE, opened.route, lastContact = lastContact))
                    }
                    override fun heartbeat() { lastContact = System.currentTimeMillis() }
                    override fun sent() { lastContact = System.currentTimeMillis() }
                    override fun received() { lastContact = System.currentTimeMillis() }
                }
                LiveSession(opened.channel, peer.mode, local, peer.identity, server = false, store = app.store, events = events,
                    pause = { nap(it) && app.settings.peer()?.identity == peer.identity && app.settings.syncEnabled },
                    running = { running }).run()
                if (!running) break
                publish(SyncStatus(Phase.RETRYING, problem = getString(R.string.problem_dropped), lastContact = lastContact))
            } catch (e: Exception) {
                if (!running) break
                publish(SyncStatus(Phase.RETRYING, problem = describe(e), lastContact = lastContact))
            } finally {
                current = null
            }
            nap(lock.withLock { backoff.nextDelay() })
        }
        if (running) stopSelfFromWorker()
    }

    private fun stopSelfFromWorker() {
        android.os.Handler(mainLooper).post { stop() }
    }

    private fun describe(e: Exception): String = when {
        e.message == "relay-denied" -> getString(R.string.problem_relay_denied)
        e.message == "relay-no-peer" -> getString(R.string.problem_pc_offline)
        e.message == "relay-unavailable" -> getString(R.string.problem_relay_down)
        e.message == "no-route" -> getString(R.string.problem_no_route)
        e is SSLException -> getString(R.string.problem_tls)
        e is UnknownHostException -> getString(R.string.problem_dns)
        e is ConnectException || e is SocketTimeoutException -> getString(R.string.problem_pc_unreachable)
        e is IOException -> getString(R.string.problem_dropped)
        else -> getString(R.string.problem_unknown)
    }

    private fun notification(s: SyncStatus): Notification {
        val open = PendingIntent.getActivity(this, 0, Intent(this, MainActivity::class.java), PendingIntent.FLAG_IMMUTABLE)
        val send = PendingIntent.getActivity(this, 1, Intent(this, SendClipboardActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK), PendingIntent.FLAG_IMMUTABLE)
        return NotificationCompat.Builder(this, CHANNEL)
            .setSmallIcon(R.drawable.ic_tile)
            .setContentTitle(statusTitle(this, s))
            .setContentText(s.problem ?: getString(R.string.notification_hint))
            .setContentIntent(open)
            .addAction(0, getString(R.string.action_send_clipboard), send)
            .setOngoing(true)
            .setOnlyAlertOnce(true)
            .setSilent(true)
            .setForegroundServiceBehavior(NotificationCompat.FOREGROUND_SERVICE_IMMEDIATE)
            .build()
    }

    companion object {
        private const val CHANNEL = "sync"
        private const val NOTIFICATION_ID = 1
        const val ACTION_WAKE = "daste.android.WAKE"
        const val ACTION_RECONNECT = "daste.android.RECONNECT"

        fun createChannel(context: Context) {
            val nm = context.getSystemService(NotificationManager::class.java)
            nm.createNotificationChannel(NotificationChannel(CHANNEL, context.getString(R.string.channel_sync), NotificationManager.IMPORTANCE_LOW).apply {
                setShowBadge(false)
            })
        }

        /** Starts or nudges the service. Only call while the app is in the foreground. */
        fun start(context: Context, action: String = ACTION_WAKE) {
            val app = context.applicationContext as DasteApp
            if (app.settings.peer() == null || !app.settings.syncEnabled) {
                context.stopService(Intent(context, SyncService::class.java)); return
            }
            runCatching { ContextCompat.startForegroundService(context, Intent(context, SyncService::class.java).setAction(action)) }
        }

        fun stop(context: Context) { context.stopService(Intent(context, SyncService::class.java)) }

        fun statusTitle(context: Context, s: SyncStatus): String = when (s.phase) {
            Phase.NOT_PAIRED -> context.getString(R.string.status_not_paired)
            Phase.OFF -> context.getString(R.string.status_off)
            Phase.CONNECTING -> context.getString(R.string.status_connecting)
            Phase.ONLINE -> context.getString(if (s.route == daste.sync.RouteKind.RELAY) R.string.status_online_relay else R.string.status_online_direct)
            Phase.RETRYING -> context.getString(R.string.status_retrying)
        }
    }
}
