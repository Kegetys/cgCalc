plugins {
  id("com.android.application")
  id("org.jetbrains.kotlin.android")
  id("org.jetbrains.kotlin.plugin.compose")
}

// The version comes from src/version.h (CGCALC_VERSION_MAJOR / MINOR), shared with Windows and Linux
val versionH = rootProject.file("../src/version.h").readText()
fun versionPart(name: String) = Regex("CGCALC_VERSION_$name\\s+(\\d+)").find(versionH)!!.groupValues[1]
val cgcalcVersion = versionPart("MAJOR") + "." + versionPart("MINOR")

android {
  namespace = "com.cgcalc"
  compileSdk = 36
  ndkVersion = "30.0.16248370"

  defaultConfig {
    applicationId = "com.cgcalc"
    minSdk = 28
    targetSdk = 36
    versionCode = 1
    versionName = cgcalcVersion
    ndk { abiFilters += listOf("arm64-v8a", "x86_64") }
    externalNativeBuild { cmake { cppFlags += "-std=c++17" } }
  }

  buildTypes {
    release {
      isMinifyEnabled = false

      // Hand-installed only: signed with the debug key so a release build installs too
      signingConfig = signingConfigs.getByName("debug")
    }
  }

  externalNativeBuild {
    cmake {
      path = file("src/main/cpp/CMakeLists.txt")
      version = "4.1.2"
    }
  }

  compileOptions {
    sourceCompatibility = JavaVersion.VERSION_17
    targetCompatibility = JavaVersion.VERSION_17
  }

  kotlin { compilerOptions { jvmTarget.set(org.jetbrains.kotlin.gradle.dsl.JvmTarget.JVM_17) } }
  buildFeatures { compose = true }
}

dependencies {
  implementation(platform("androidx.compose:compose-bom:2025.10.00"))
  implementation("androidx.activity:activity-compose:1.10.1")
  implementation("androidx.compose.ui:ui")
  implementation("androidx.compose.foundation:foundation")
  implementation("androidx.compose.material3:material3")
}
