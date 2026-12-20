@file:Suppress("UnstableApiUsage")

pluginManagement {
    repositories {
        gradlePluginPortal()
        google()
        mavenCentral()
    }
}

dependencyResolutionManagement {
    repositoriesMode.set(RepositoriesMode.FAIL_ON_PROJECT_REPOS)
    repositories {
        google()
        mavenCentral()
        // libaums, at the commit EtchDroid builds with (gradle/libs.versions.toml)
        maven(url = "https://jitpack.io")
    }
}

rootProject.name = "ZyperOS Installer"
include(":app")
