# QSimpleUpdater

<a href="#">
    <img width="112px" height="112px" src="etc/icon.png" align="right" />
</a>

[![Build Status](https://github.com/alex-spataru/QSimpleUpdater/actions/workflows/main.yml/badge.svg)](https://github.com/alex-spataru/QSimpleUpdater/actions/workflows/main.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE.md)

Your Qt application, kept up to date, in three lines.

```cpp
#include <QSimpleUpdater.h>

const QString url = "https://example.com/updates.json";
QSimpleUpdater::getInstance()->checkForUpdates(url);
```

That's the whole integration. If a newer version is out, your user is asked, sees this, and a moment later the installer is running:

[![Downloading](etc/screenshots/downloading.png)](etc/screenshots/)

Nothing to host but a small JSON file. No server-side code, no accounts, no daemon.

## How it works

1. You publish a JSON file that says "the latest version is 2.0.0, and here is where to get it".
2. Your application asks QSimpleUpdater to look at that file.
3. If the version there is newer than the one running, the user is asked, the update is downloaded with a progress bar, and the installer is opened.

Every step can be switched off or replaced with your own code, and you will find out how below. But you don't have to.

## Add it to your project

QSimpleUpdater needs Qt 6, CMake 3.22 or later and a C++17 compiler.

```cmake
add_subdirectory(3rd-party/QSimpleUpdater)
target_link_libraries(MyApp PRIVATE QSimpleUpdater)
```

Built this way it is a static library and brings nothing else along: no tests, no example.

## Tell it about your releases

Put a file like this somewhere your users can reach:

```json
{
  "updates": {
    "windows": {
      "latest-version": "2.0.0",
      "download-url": "https://example.com/MyApp-2.0.0-setup.exe",
      "changelog": "<p>Twice as fast, half the bugs.</p>"
    },
    "osx": {
      "latest-version": "2.0.0",
      "download-url": "https://example.com/MyApp-2.0.0.dmg",
      "changelog": "<p>Twice as fast, half the bugs.</p>"
    },
    "linux": {
      "latest-version": "2.0.0",
      "download-url": "https://example.com/MyApp-2.0.0.AppImage",
      "changelog": "<p>Twice as fast, half the bugs.</p>"
    }
  }
}
```

One entry per platform, and each application reads its own. When you ship 2.1.0, edit the file. That is your whole release process.

## Make it yours

Everything is configured per URL, before you call `checkForUpdates()`.

**Check quietly at startup, and only speak up when there is news.** This is the default. To also say "you are up to date" when the user clicks *Check for updates* in a menu:

```cpp
updater->setNotifyOnFinish(url, true);
```

**Show your own interface.** Turn the prompts off and ask when the check is done:

```cpp
updater->setNotifyOnUpdate(url, false);

connect(updater, &QSimpleUpdater::checkingFinished, [=](const QString& url) {
  if (updater->getUpdateAvailable(url))
    showMyBanner(updater->getLatestVersion(url), updater->getChangelog(url));
});
```

**Install it yourself.** Let the library download, and take over from there:

```cpp
updater->setUseCustomInstallProcedures(url, true);

connect(updater, &QSimpleUpdater::downloadFinished,
        [](const QString& url, const QString& file) { runSilentInstaller(file); });
```

**Update parts of your application separately.** A URL is the name of an updater, so plugins, data packs and the application itself can each have their own:

```cpp
updater->setModuleName(texturesUrl, "Textures");
updater->setModuleVersion(texturesUrl, "0.4");
updater->checkForUpdates(texturesUrl);

updater->checkForUpdates(applicationUrl);
```

## Where updates can live

Not every update lives on a public web server. The definitions file and the update can each come from any of these:

| Where | Looks like | Notes |
|-------|-----------|-------|
| Web server | `https://example.com/updates.json` | The usual choice. `http://` works too. |
| FTP server | `ftp://ftp.example.com/pub/updates.json` | Anonymous, or with a user name and password. |
| File share | `smb://fileserver/updates/updates.json` | A Windows share, read through the operating system. |
| A folder | `file:///srv/updates/updates.json` or `C:/Updates/updates.json` | A mounted share, a USB stick, a UNC path. |

Mix them freely: definitions on the intranet share, installer on the CDN.

### Staying safe

An updater downloads a program and runs it, so it should be picky about whom it listens to. QSimpleUpdater follows three rules, and you never have to think about them unless you break one:

1. **A page to open must be a web page.** `open-url` is honoured for `http` and `https` only.
2. **The internet cannot reach into the machine.** Definitions from a network server cannot name a `file:` or `smb:` download. Definitions that are already on the machine or a share can.
3. **A checksum is a promise.** Give the definitions the file's SHA-256 and the download is verified before anyone can open it. A file that does not match is deleted.

```json
"download-url": "ftp://mirror.example.com/MyApp-2.0.0-setup.exe",
"sha256": "9f86d081884c7d659a2feaa0c55ad015a3bf4f1b2b0b822cd15d6c15b0f00a08"
```

The checksum is optional, and it matters most when the download travels in the clear (`http`, `ftp`) while the definitions do not (`https`, a share): it is then the only thing that proves the file is yours. The library downloads without one, and says so in the log.

A download the rules refuse reads as no download at all: `getDownloadUrl()` is empty, a line in the log says why, and a user who says yes to the update is told to get it from your website.

## Going deeper

<details>
<summary><b>Every field of the definitions file</b></summary>

| Field | Type | Meaning |
|-------|------|---------|
| `latest-version` | string | The newest version, for example `"2.0.0"` or `"v1.3.0-beta2"`. |
| `download-url` | string | Where the update is. |
| `changelog` | string | Shown to the user. HTML is fine. |
| `open-url` | string | A web page to open instead of downloading anything. Wins over `download-url`. |
| `mandatory-update` | boolean | When `true`, saying no closes the application. `mandatory` is read too. |
| `sha256` | string | The SHA-256 of the download, 64 hexadecimal digits. |

The platform keys are `windows`, `osx`, `linux`, `ios` and `android`. To tell an AppImage from a Flatpak, or arm64 from x86, make up your own and call `setPlatformKey(url, "linux-arm64")`.

</details>

<details>
<summary><b>How versions are compared</b></summary>

Versions read `1.2.3`, with an optional `v` in front and an optional pre-release suffix.

| Installed | Latest | Update? | Why |
|-----------|--------|---------|-----|
| `1.2.3` | `1.2.4` | yes | Numbers compare as numbers: `1.10.0` is newer than `1.9.0`. |
| `v1.0.0` | `1.0.0` | no | The `v` is ignored. |
| `1.0.0-rc2` | `1.0.0` | yes | A release beats any pre-release of the same number. |
| `1.0.0-alpha3` | `1.0.0-beta1` | yes | Suffixes compare alphabetically: alpha, beta, rc. |
| `1.0.0-rc9` | `1.0.0-rc10` | yes | And their numbers numerically. |

The same logic is yours to call: `QSimpleUpdater::compareVersions(remote, local)`.

</details>

<details>
<summary><b>Every setting</b></summary>

All of them take the URL first.

| Function | Default | What it does |
|----------|---------|--------------|
| `setModuleVersion` | the application's version | The installed version to compare with. |
| `setModuleName` | the application's name | The name in the prompts. |
| `setNotifyOnUpdate` | `true` | Ask the user when an update is found. |
| `setNotifyOnFinish` | `false` | Report every check, "up to date" included. |
| `setDownloaderEnabled` | `true` | Download in the built-in dialog. Off, the download URL goes to the browser. |
| `setDownloadDir` | the user's Downloads folder | Where the update is saved. |
| `setUseCustomInstallProcedures` | `false` | You install the file; the library only downloads it. |
| `setUseCustomAppcast` | `false` | You read the definitions file; see below. |
| `setMandatoryUpdate` | `false` | Saying no closes the application. The definitions file can override it. |
| `setPlatformKey` | by platform | Which entry of the definitions file to read. |
| `setUserAgentString` | `Name/Version (Qt; QSimpleUpdater)` | Sent to web servers. |
| `setDownloadUserName`, `setDownloadPassword` | none | Offered to a server that asks for a login. |

Each has a getter, and four signals tell you what happened:

| Signal | When |
|--------|------|
| `checkingFinished(url)` | After every check, whatever the outcome. |
| `downloadFinished(url, file)` | The update is on disk, whole and verified. |
| `downloadFailed(url, reason)` | The download could not be completed. Nothing is left on disk. |
| `appcastDownloaded(url, data)` | The definitions file, when you read it yourself. |

</details>

<details>
<summary><b>Logins, proxies and other office furniture</b></summary>

- **A server that wants a login.** Call `setDownloadUserName()` and `setDownloadPassword()`. Web servers get them only when they ask; an FTP server gets them at login. Without them, the user is asked in a dialog when a download needs one.
- **A proxy.** The library goes through Qt's proxy settings, which follow the system unless your application says otherwise. A proxy that wants a login gets the same dialog.
- **A file share.** On Windows, `smb://server/share/file` and `\\server\share\file` are read directly. On macOS and Linux the share has to be mounted, and the library finds it wherever it is mounted. The operating system does the SMB work and the authentication.
- **FTP.** Passive mode, binary, with a login or anonymously. FTP sends everything in the clear, the password included, which is exactly what the checksum above is for.
- **Something else entirely.** XML, a signed manifest, your own format: `setUseCustomAppcast(url, true)` hands you the raw bytes in `appcastDownloaded()` and the library interprets nothing.

</details>

<details>
<summary><b>Building it on its own, and running the tests</b></summary>

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

The tests bring their own web server and FTP server, both on the loopback interface, and a robot that clicks through the dialogs. They need no network, no display and no person, and they never open anything on your machine.

| Option | Standalone | As a subproject | Meaning |
|--------|-----------|-----------------|---------|
| `QSIMPLE_UPDATER_BUILD_SHARED` | OFF | OFF | Shared library instead of static |
| `QSIMPLE_UPDATER_BUILD_TESTS` | ON | OFF | Build the tests |
| `QSIMPLE_UPDATER_BUILD_TUTORIAL` | OFF | OFF | Build the example in [tutorial](tutorial) |
| `QSIMPLE_UPDATER_INSTALL` | ON | OFF | Install rules and a CMake package (`find_package(QSimpleUpdater)`) |
| `QSIMPLE_UPDATER_COVERAGE` | OFF | OFF | Instrument for a coverage report (GCC, Clang) |

</details>

<details>
<summary><b>Upgrading from 2.x</b></summary>

Your code compiles as it is: no function was renamed or removed. What changed is around it.

- **Qt 6 and CMake only.** The qmake files are gone, and so is Qt 5.
- **The three safety rules above are new.** Definitions that worked with 2.x keep working, with two exceptions that were never a good idea: an `open-url` that is not a web page, and definitions on a server that point at a file on the user's machine.
- **`mandatory` now means `mandatory-update`.** 2.x ignored the short spelling. If your definitions say `"mandatory": true`, 3.0 enforces it.
- **A failed download says so.** The dialog shows the reason and `downloadFailed()` is emitted. Before, it sat on "Downloading updates" forever.
- **Sizes are honest.** A 1.9 MB file is no longer announced as 1 MB.
- **The file is named after the path of the URL.** `setup.exe?token=abc` is saved as `setup.exe`.
- **The user name and password are also offered for the definitions file**, not only for the download.
- **Embedded in another project, the tests are off** unless you turn them on. `QSU_QT_VERSION_MAJOR` is ignored.

</details>

## License

QSimpleUpdater is released under the [MIT](LICENSE.md) license.

The repository follows the [REUSE](https://reuse.software) specification: every source file names its copyright holder and license in its header, [REUSE.toml](REUSE.toml) covers the files that cannot, and the license text is in [LICENSES](LICENSES).
