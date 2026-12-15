plugins { id("com.android.application"); id("org.jetbrains.kotlin.android"); id("dev.flutter.flutter-gradle-plugin") }
android {
    namespace = "rocks.halhadus.s3key"
    compileSdk = flutter.compileSdkVersion
    ndkVersion = flutter.ndkVersion
    compileOptions { sourceCompatibility = JavaVersion.VERSION_17; targetCompatibility = JavaVersion.VERSION_17 }
    kotlinOptions { jvmTarget = "17" }
    defaultConfig {
        applicationId = "rocks.halhadus.s3key"
        minSdk = 28
        targetSdk = flutter.targetSdkVersion
        versionCode = flutter.versionCode
        versionName = flutter.versionName
        ndk { abiFilters += listOf("arm64-v8a", "x86_64") }
    }
    signingConfigs {
        create("release") {
            val path = System.getenv("S3KEY_ANDROID_KEYSTORE")
            if (path != null) { storeFile = file(path); storePassword = System.getenv("S3KEY_ANDROID_STORE_PASSWORD"); keyAlias = System.getenv("S3KEY_ANDROID_KEY_ALIAS"); keyPassword = System.getenv("S3KEY_ANDROID_KEY_PASSWORD") }
        }
    }
    buildTypes { release { signingConfig = signingConfigs.getByName("release") } }
}
flutter { source = "../.." }
