pluginManagement {
    repositories {
        google()
        mavenCentral()
        gradlePluginPortal()
    }
    plugins {
        id("com.android.application") version "8.10.1"
        id("org.jetbrains.kotlin.android") version "2.1.21"
        id("org.jetbrains.kotlin.plugin.compose") version "2.1.21"
        id("org.jetbrains.kotlin.jvm") version "2.1.21"
    }
}
dependencyResolutionManagement {
    repositoriesMode.set(RepositoriesMode.FAIL_ON_PROJECT_REPOS)
    repositories {
        google()
        mavenCentral()
    }
}
rootProject.name = "DasteAndroid"
include(":protocol")
// The Android app needs the Android SDK and Google's Maven repository. Set
// DASTE_PROTOCOL_ONLY=1 to build and test only the portable protocol module.
if (System.getenv("DASTE_PROTOCOL_ONLY") != "1") include(":app")
