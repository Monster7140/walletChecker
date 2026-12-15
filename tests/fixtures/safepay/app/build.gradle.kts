android {
    defaultConfig {
        minSdk = 26
        targetSdk = 35
    }
    buildTypes {
        release {
            isMinifyEnabled = true
            isShrinkResources = true
        }
        debug {
            isMinifyEnabled = false
        }
    }
}
dependencies {
    implementation("com.squareup.okhttp3:okhttp:4.12.0")
}
