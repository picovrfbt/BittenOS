package com.bittenos.app

/**
 * Which of the two apps this is. One source builds both:
 *  - BittenOS, the full app, for the mask's own phone on the mask's WiFi.
 *  - BittenOS Link, for the personal phone with the SIM: its calls and texts go to the mask, and
 *    a few mask controls come back, all over Bluetooth.
 */
object Role {
    val link = BuildConfig.FLAVOR == "link"
    /** The file on the GitHub release this app updates itself from */
    val apkName = if (link) "BittenOS-Link.apk" else "BittenOS.apk"
}
