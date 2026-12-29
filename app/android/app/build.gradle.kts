import java.util.Properties

plugins {
    id("com.android.application")
    // The Flutter Gradle Plugin must be applied after the Android and Kotlin Gradle plugins.
    id("dev.flutter.flutter-gradle-plugin")
}

// Clé de publication, gardée hors du projet. Sans elle, l'appli est signée avec la clé de test.
val cle = File(System.getProperty("user.home"), ".config/musync/cle.properties")

android {
    namespace = "com.musync.musync2"
    compileSdk = flutter.compileSdkVersion
    ndkVersion = flutter.ndkVersion

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    defaultConfig {
        applicationId = "com.musync.musync2"
        minSdk = 28
        externalNativeBuild { cmake { arguments += "-DANDROID_STL=c++_static" } }
        ndk { abiFilters += listOf("arm64-v8a") }
        targetSdk = flutter.targetSdkVersion
        // Uses the version code from pubspec.yaml. When using split APKs, 1000 * ABI_VERSION
        // is added automatically by Flutter. (https://developer.android.com/studio/build/configure-apk-splits#configure-APK-versions)
        // You can force using the value of versionCode by specifying the `-P force-version-code-ignoring-abi=true`
        // flag during build.
        versionCode = flutter.versionCode
        versionName = flutter.versionName
    }

    externalNativeBuild { cmake { path = file("../../../natif/CMakeLists.txt"); version = "3.22.1" } }

    if (cle.exists()) {
        val c = Properties().apply { cle.inputStream().use { load(it) } }
        signingConfigs.create("publication") {
            storeFile = File(c.getProperty("storeFile")); storePassword = c.getProperty("password")
            keyAlias = c.getProperty("keyAlias"); keyPassword = c.getProperty("password")
        }
    }

    buildTypes {
        release {
            signingConfig = signingConfigs.getByName(if (cle.exists()) "publication" else "debug")
        }
    }
}

kotlin {
    compilerOptions {
        jvmTarget = org.jetbrains.kotlin.gradle.dsl.JvmTarget.JVM_17
    }
}

flutter {
    source = "../.."
}
