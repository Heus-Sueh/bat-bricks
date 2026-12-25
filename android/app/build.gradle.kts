plugins {
    id("com.android.application")
}

android {
    namespace = "org.batbricks.app"
    compileSdk = 35

    defaultConfig {
        applicationId = "org.batbricks.app"
        minSdk = 26
        targetSdk = 35
        versionCode = 1
        versionName = "0.1.0-m1"

        ndk {
            abiFilters += listOf("arm64-v8a")
        }

        externalNativeBuild {
            cmake {
                arguments += listOf(
                    "-DANDROID_STL=c++_shared",
                    "-DBAT_BRICKS_BUILD_TESTS=OFF",
                    "-DBAT_BRICKS_ENABLE_SDL3=OFF",
                    "-DBAT_BRICKS_ENABLE_FFMPEG=OFF"
                )
            }
        }
    }

    buildTypes {
        release {
            isMinifyEnabled = false
        }
        debug {
            isDebuggable = true
        }
    }

    externalNativeBuild {
        cmake {
            path = file("../../CMakeLists.txt")
            version = "3.22.1"
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}
