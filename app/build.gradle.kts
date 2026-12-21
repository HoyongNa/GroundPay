plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

android {
    namespace = "ai.groundstudio.pay"
    compileSdk = 35
    ndkVersion = "26.3.11579264"

    defaultConfig {
        applicationId = "ai.groundstudio.pay"
        minSdk = 26
        targetSdk = 35
        versionCode = 4
        versionName = "2.0.0-homeostatic-poc"

        ndk { abiFilters += listOf("arm64-v8a", "armeabi-v7a") }
        externalNativeBuild {
            cmake {
                cFlags += listOf("-O3", "-std=c11", "-ffp-contract=off")
            }
        }
    }

    signingConfigs {
        val ks = file("groundpay.p12")
        create("release") {
            if (ks.exists()) {
                storeFile = ks
                storeType = "PKCS12"
                storePassword = System.getenv("GPAY_KEYSTORE_PASS") ?: "groundpay2026"
                keyAlias = System.getenv("GPAY_KEY_ALIAS") ?: "groundpay"
                keyPassword = System.getenv("GPAY_KEYSTORE_PASS") ?: "groundpay2026"
            }
        }
    }

    buildTypes {
        getByName("release") {
            isMinifyEnabled = true
            isShrinkResources = true
            proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt"), "proguard-rules.pro")
            val ks = file("groundpay.p12")
            signingConfig = if (ks.exists()) signingConfigs.getByName("release") else signingConfigs.getByName("debug")
        }
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "3.22.1"
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    kotlinOptions { jvmTarget = "17" }
}
