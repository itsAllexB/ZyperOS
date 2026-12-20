# ZyperOS Installer for Android: notes for working on it

The app does what the desktop installer (`apps/installer/src-tauri/src/`) does, the
same way, file for file where it can:

| The app | The desktop installer | What |
|---|---|---|
| `Pages.kt`, `ui/Installer.kt` | `ui/app.js`, `ui/index.html` | The pages, in their order (`FLOW`), which one shows when (`applies`), what keeps Next off (`problem`, `blocker`), the defaults, the review, the working and finished screens' words |
| `CardReaders.kt`, `core/CardProbe.java` | `cards.rs` | The cards to choose: here the USB card readers, and the card in one read by its table and its partitions' labels |
| `core/HomeFile.java` | `home.rs` | The home's systems an erase leaves off, in `zyperos-home.txt` |
| `core/UpdatePlanner.java` | `writer.rs` (`plan_update`, `table_of`) | An update's span, the card's table checked against the image's, the boot partition's name |
| `core/SquashFs.java`, `core/ClosedLists.java` | `squashfs.rs`, `closed.rs` | The closed files an image's own system lists, its 1.0.6 to 1.1.0 table, each file checked |
| `core/BootFat.java` | `closed.rs` `into_boot` (the fatfs crate) | Files into the image's boot partition, written over, read back |
| `core/R36sBoot.java`, `core/BootLines.java` | `r36s.rs`, `carried.rs` | The R36S's board lines in `r36s-boot.txt`, the line naming a handheld another's image carries (`brick-boot.txt`), each read back |
| `core/ImageHead.java` | `image.rs` `device_of` | Which handheld an image is for, from its boot partition's label |
| `core/Inquiry.java`, `FlashDrive.kt` | `cards.rs` (`FLASH_DRIVE_VENDOR`) | A handheld's Flash Drive, known by its SCSI inquiry |
| `Releases.kt`, `core/ReleaseTag.java`, `core/Sums.java` | `release.rs` (`kit_tag`, `release_for`) | The release the app writes (the latest, or a release candidate's or a test kit's own), its `SHA256SUMS`, a download checked against it |
| `Preparer.kt` | `install.rs` `write_here` | The image made ready: closed files, board line, read back |
| `ImageProvider.kt` | `closed.rs` `Overlay`, `image.rs` `open` | The edited boot partition, then the rest of the image unpacked as it is read |
| `CardHold.kt` | `device.rs` (eject) | The card left alone after the write |

The `core/` classes are plain Java with no Android in them, so the unit
tests (`app/src/test/`) run them on any JVM, on the desktop installer's own
squashfs fixtures and the card's own `r36s-boot.txt`, and port its tests.

## The shared data

`app/src/main/assets/installer-data.json` is written by
`tools/installer-data.py` (`make installer-data`) from `config/handhelds`,
`config/devices`, each profile, each build's `.mk`, the desktop installer's
`r36s.rs`, `install.rs`, `closed.rs` and `release.rs`, and plastron's
`usbdrive` inquiry. Never edit it by hand. `make check-installer-data` fails
when it is stale, and the desktop's cargo tests hold it to their tables
(`the_android_app_*`). The app shows the handhelds a release carries
(`released`); a new one there shows up here with no code change.

## The write

1. The home's pages (`ZyperHomeActivity`, `ZyperViewModel`, the rules in
   `Pages`) choose the handheld, the card reader (Android asks once whether
   the app may use it, then `CardReaders` reads the card in it), what to do,
   the board, the image, the home's systems, and end on the review.
2. `ZyperViewModel` gets the image: the release's (`Releases`), downloaded
   only when `SHA256SUMS` names it and checked for its size and sum, or the
   player's file (an `.img.xz` copied into the cache when it is chosen, an
   `.img` read where it is), and shows it on the working screen.
3. `Preparer` checks the image is ZyperOS for the handheld picked, reads the
   closed files its own lists name (Brick's system only) and fetches each one
   (kept, checked, in the app's files for the next card), unpacks the image's
   first bytes through its boot partition, puts the files, the R36S's board
   line and the home's systems in, and reads all of it back.
4. `ImageProvider` serves those first bytes, then the rest of the image from
   the `.xz` (seeking by its blocks) or the `.img`, as one image of a known
   size.
5. The home starts EtchDroid's `WorkerService` on the reader chosen and its
   `ProgressActivity`, which goes on with the working screen and ends on the
   finished screen (`Writes.handed` carries the write's words to it). The
   service refuses a handheld's Flash Drive (`FlashDrive`), checks the card
   for an update (`UpdatePlanner`, `UpdateRegistry`), writes, reads the whole
   card back, and on success hands its claimed reader to `CardHold` instead
   of letting it go, so Android doesn't take the card back.

## The app's own update

`SelfUpdate.kt` follows the desktop installer's `selfupdate.rs` and its chip
(`apps/installer/ui/app.js`, `renderUpdate`), with Android's own way to replace an
app that wasn't installed from a store:

1. **The look:** once per start, the repository's `releases/latest` (whatever
   release the app writes images from). `core/AppUpdate` says whether it
   offers a newer app: a published release of this repository, newer by the
   desktop's version order, with `ZyperOS-Installer-<version>-Android.apk`.
2. **The download:** into the app's cache (`app-update/`, which the write's
   cleaning leaves alone), against the release's `SHA256SUMS` like an image.
   Then Android reads the APK (`getPackageArchiveInfo`, with `GET_SIGNATURES`
   too: Android 9 reads an archive's certificates only with it): it must be
   `com.zyperos.installer`, at that version, with a higher version code, and
   signed now by exactly the certificates that sign this copy. Android would
   refuse an update signed with another key anyway (`INSTALL_FAILED_UPDATE_INCOMPATIBLE`),
   after the player said yes; this says so before.
3. **The install:** a `PackageInstaller` session (`MODE_FULL_INSTALL`), the
   APK written into it and committed with a `PendingIntent` to
   `SelfUpdateReceiver`, which isn't exported, so its answers are only
   Android's. `REQUEST_INSTALL_PACKAGES` is in the manifest: the first time,
   Android asks the player to let the app install apps. Android's
   `STATUS_PENDING_USER_ACTION` question is shown by the home, only while it
   is on screen; a no (`STATUS_FAILURE_ABORTED`) offers the install again.
   Putting the new app in place ends this one, so it is refused while a card
   is being written (`Writes.busy`), and the chip is hidden on the working
   screen.

A debug build is signed with the debug key, so its chip is the releases
page. To try the whole way on a phone, install a build of an older version
signed with the release key, and open it while the latest release carries the
app. The chip's states are among the pages' pictures (`11-update-*`).

## Pictures of the pages

`app/src/androidTest/.../PagesPictures.kt` draws every page from made-up
states, as the desktop page's `demo()` does, and saves each one as a PNG:
`./gradlew connectedDebugAndroidTest` on an emulator or a phone puts them in
`app/build/outputs/connected_android_test_additional_output/`.

## Translations

The app's own words are `res/values/zyper_strings.xml`, in the firmware's
ten languages (`values-de`, `-es`, `-fr`, `-it`, `-ja`, `-ko`, `-pt-rBR`,
`-vi`, `-zh-rCN`), with `res/strings/GLOSSARY.md`'s terms: "write", never "flash".
EtchDroid's own screens keep its `strings.xml` in those languages.

## Releases

There is no release of the app on its own: a tag `v<version>` is ZyperOS's,
and `release.yml` builds the APK into that release (the [README](../README.md),
"Releases and signing"). `tools/set-version.sh <version>` sets the app's
`versionName` with ZyperOS's; the version code follows from it
(`app/build.gradle.kts`, `versionCodeOf`).
