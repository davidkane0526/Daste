package daste.android

import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.LinearGradient
import android.graphics.Paint
import android.graphics.Shader
import androidx.activity.ComponentActivity
import androidx.activity.enableEdgeToEdge
import androidx.compose.ui.test.junit4.createAndroidComposeRule
import androidx.compose.ui.test.longClick
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onFirst
import androidx.compose.ui.test.performTouchInput
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import daste.android.ui.DasteTheme
import daste.android.ui.HomeContent
import daste.android.ui.PairContent
import daste.android.ui.RoutesDialog
import daste.android.ui.SettingsContent
import daste.sync.DeviceIdentity
import daste.sync.Invite
import daste.sync.LiveMode
import daste.sync.RouteKind
import daste.sync.newSecretHex
import daste.sync.newWireId
import org.junit.Before
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import java.io.File
import java.io.FileOutputStream

/**
 * Not a pass/fail UI test: it renders every screen with realistic sample data
 * and saves a full-screen picture, so layouts can be checked at phone sizes.
 */
@RunWith(AndroidJUnit4::class)
class ScreenshotTest {
    @get:Rule val rule = createAndroidComposeRule<ComponentActivity>()

    private val instrumentation = InstrumentationRegistry.getInstrumentation()
    private val context = instrumentation.targetContext
    private val tag = InstrumentationRegistry.getArguments().getString("tag", "x")
    private val now = System.currentTimeMillis()

    @Before fun edgeToEdge() { rule.activityRule.scenario.onActivity { it.enableEdgeToEdge() } }

    private fun shot(name: String) {
        rule.waitForIdle()
        Thread.sleep(1200)
        rule.waitForIdle()
        val bitmap = instrumentation.uiAutomation.takeScreenshot() ?: error("no screenshot")
        val dir = File(context.filesDir, "shots").apply { mkdirs() }
        FileOutputStream(File(dir, "${tag}_$name.png")).use { bitmap.compress(Bitmap.CompressFormat.PNG, 100, it) }
    }

    private fun sampleImage(): File {
        val file = File(context.cacheDir, "sample.png")
        val bmp = Bitmap.createBitmap(1200, 700, Bitmap.Config.ARGB_8888)
        val c = Canvas(bmp)
        c.drawPaint(Paint().apply { shader = LinearGradient(0f, 0f, 1200f, 700f, Color.rgb(64, 90, 230), Color.rgb(250, 160, 90), Shader.TileMode.CLAMP) })
        c.drawCircle(900f, 250f, 140f, Paint().apply { color = Color.WHITE; alpha = 180 })
        FileOutputStream(file).use { bmp.compress(Bitmap.CompressFormat.PNG, 100, it) }
        return file
    }

    private val history by lazy {
        listOf(
            ClipRow(6, true, "会议改到周四下午三点，地点还是 3 楼小会议室。记得带上周的测量数据和样品清单，另外把新的 IV 曲线也打印两份。", null, now - 60_000, false, false),
            ClipRow(5, false, "https://github.com/davidkane0526/Daste/pull/new/claude/android-client", null, now - 5 * 60_000, true, false),
            ClipRow(4, true, null, sampleImage(), now - 30 * 60_000, false, false),
            ClipRow(3, false, "好的，收到", null, now - 3 * 3_600_000, false, false),
            ClipRow(2, false, "一张很大的截图", null, now - 26 * 3_600_000, false, true),
        )
    }

    private val peer = Peer(
        identity = DeviceIdentity(newWireId(), newSecretHex()),
        mode = LiveMode.TEXT_AND_IMAGES,
        relayHost = "relay.example.net", relayPort = 7843, relayKey = newSecretHex(),
        directHost = "100.101.102.103", directPort = 7842, pairedAt = now,
    )

    private fun home(status: SyncStatus, mode: LiveMode?, rows: List<ClipRow>) = rule.setContent {
        DasteTheme { HomeContent(status, mode, rows, {}, {}, {}, {}, {}, {}, {}) }
    }

    @Test fun homeUnpaired() { home(SyncStatus(Phase.NOT_PAIRED), null, emptyList()); shot("01_home_unpaired") }

    @Test fun homeOnline() {
        home(SyncStatus(Phase.ONLINE, RouteKind.RELAY, lastContact = now - 2_000), LiveMode.TEXT_AND_IMAGES, history)
        shot("02_home_online")
    }

    @Test fun homeMenu() {
        home(SyncStatus(Phase.ONLINE, RouteKind.DIRECT, lastContact = now), LiveMode.TEXT_AND_IMAGES, history)
        rule.onAllNodesWithText("会议改到", substring = true).onFirst().performTouchInput { longClick() }
        shot("03_home_menu")
    }

    @Test fun homeRetryingTextOnly() {
        home(SyncStatus(Phase.RETRYING, problem = context.getString(R.string.problem_pc_offline), lastContact = now - 3_600_000), LiveMode.TEXT, emptyList())
        shot("04_home_retrying_text_only")
    }

    private val invite = Invite(DeviceIdentity(newWireId(), newSecretHex()), "relay.example.net", 7843, now / 1000 + 3600,
        newSecretHex(), LiveMode.TEXT_AND_IMAGES, true, newSecretHex())

    @Test fun pairPreview() {
        rule.setContent { DasteTheme { PairContent(invite.encode(), {}, false, null, {}, {}, {}) } }
        shot("05_pair_preview")
    }

    @Test fun pairFailed() {
        rule.setContent {
            DasteTheme { PairContent(invite.encode(), {}, false, "电脑现在没在等配对。请让电脑上的邀请窗口保持打开再试。", {}, {}, {}) }
        }
        shot("06_pair_failed")
    }

    @Test fun pairBadCode() {
        rule.setContent { DasteTheme { PairContent("DASTE3|bad", {}, false, null, {}, {}, {}) } }
        shot("09_pair_bad_code")
    }

    @Test fun settings() {
        rule.setContent { DasteTheme { SettingsContent(peer, true, false, newWireId(), "0.1.0-android.1", {}, {}, {}, {}, {}, {}, {}) } }
        shot("07_settings")
    }

    @Test fun routes() {
        rule.setContent { DasteTheme { RoutesDialog(peer, {}, {}) } }
        shot("08_routes_dialog")
    }
}
