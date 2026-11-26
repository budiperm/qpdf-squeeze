// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 QPDF Squeeze Contributors
// Based on qpdf (https://github.com/qpdf/qpdf)

#include "ContextMenuInstaller.hh"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTextStream>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace qpdf_squeeze
{

namespace
{

struct MenuEntry {
    char const* id;
    char const* label;
    char const* nautilus_name;
    char const* args;
    bool separator_before;
};

constexpr MenuEntry kMenuEntries[] = {
    {"01_lossless",
     "Lossless (Original Resolution)",
     "1. Lossless (Original Resolution)",
     "--quick --mode lossless",
     false},
    {"02_75",
     "75% Resolution (High)",
     "2. 75 pct Resolution (High)",
     "--quick --mode downsample --resolution 75",
     false},
    {"03_50",
     "50% Resolution (Balanced)",
     "3. 50 pct Resolution (Balanced)",
     "--quick --mode downsample --resolution 50",
     false},
    {"04_25",
     "25% Resolution (Smallest)",
     "4. 25 pct Resolution (Smallest)",
     "--quick --mode downsample --resolution 25",
     false},
    {"05_custom",
     "Custom Options...",
     "5. Custom Options...",
     "--mode downsample --custom",
     true},
};

#ifdef Q_OS_WIN

constexpr wchar_t const* kWinBaseSubKey =
    L"Software\\Classes\\SystemFileAssociations\\.pdf\\shell\\QPDFSqueeze";

bool
regSetString(HKEY key, wchar_t const* value_name, QString const& value)
{
    std::wstring const wide = value.toStdWString();
    DWORD const bytes = static_cast<DWORD>((wide.size() + 1) * sizeof(wchar_t));
    LONG const rc = RegSetValueExW(
        key, value_name, 0, REG_SZ, reinterpret_cast<BYTE const*>(wide.c_str()), bytes);
    return rc == ERROR_SUCCESS;
}

bool
regSetDword(HKEY key, wchar_t const* value_name, DWORD value)
{
    LONG const rc = RegSetValueExW(
        key, value_name, 0, REG_DWORD, reinterpret_cast<BYTE const*>(&value), sizeof(DWORD));
    return rc == ERROR_SUCCESS;
}

#elif defined(Q_OS_LINUX)

QString
shellSingleQuote(QString const& value)
{
    QString escaped = value;
    escaped.replace(QStringLiteral("'"), QStringLiteral("'\\''"));
    return QStringLiteral("'") + escaped + QStringLiteral("'");
}

QString
linuxExecutablePath()
{
    QString const app_path = QCoreApplication::applicationFilePath();
    QFileInfo const fi(app_path);
    // If launched from a portable tarball layout (dist/bin/qpdf-squeeze + dist/qpdf-squeeze.sh),
    // prefer the wrapper script so LD_LIBRARY_PATH stays intact.
    QFileInfo const wrapper(fi.dir().filePath(QStringLiteral("../qpdf-squeeze.sh")));
    if (wrapper.exists() && wrapper.isExecutable()) {
        return wrapper.canonicalFilePath();
    }
    return fi.canonicalFilePath().isEmpty() ? app_path : fi.canonicalFilePath();
}

QString
linuxIconInstallPath()
{
    return QDir::homePath() +
        QStringLiteral("/.local/share/icons/hicolor/256x256/apps/qpdf-squeeze.png");
}

QString
linuxDesktopEntryPath()
{
    return QDir::homePath() + QStringLiteral("/.local/share/applications/qpdf-squeeze.desktop");
}

QString
dolphinServiceMenuPath()
{
    return QDir::homePath() +
        QStringLiteral("/.local/share/kio/servicemenus/qpdf-squeeze.desktop");
}

QString
nautilusScriptsDirPath()
{
    return QDir::homePath() +
        QStringLiteral("/.local/share/nautilus/scripts/Compress with QPDF Squeeze");
}

QString
nautilusPythonExtensionPath()
{
    return QDir::homePath() +
        QStringLiteral("/.local/share/nautilus-python/extensions/qpdf_squeeze_menu.py");
}

bool
hasNautilusPythonExtensionSupport()
{
    static char const* const kLibPaths[] = {
        "/usr/lib/nautilus/extensions-4/libnautilus-python.so",
        "/usr/lib64/nautilus/extensions-4/libnautilus-python.so",
        "/usr/lib/x86_64-linux-gnu/nautilus/extensions-4/libnautilus-python.so",
        "/usr/lib/aarch64-linux-gnu/nautilus/extensions-4/libnautilus-python.so",
    };
    for (char const* path: kLibPaths) {
        if (QFileInfo::exists(QString::fromLatin1(path))) {
            return true;
        }
    }
    return false;
}

QString
pythonStringLiteral(QString const& value)
{
    QString escaped = value;
    escaped.replace(QStringLiteral("\\"), QStringLiteral("\\\\"));
    escaped.replace(QStringLiteral("\""), QStringLiteral("\\\""));
    return QStringLiteral("\"") + escaped + QStringLiteral("\"");
}

QString
nemoActionsDirPath()
{
    return QDir::homePath() + QStringLiteral("/.local/share/nemo/actions");
}

bool
writeTextFile(QString const& path, QString const& content, bool executable = false)
{
    QFileInfo const fi(path);
    if (!QDir().mkpath(fi.absolutePath())) {
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        return false;
    }
    QTextStream out(&file);
    out << content;
    file.close();

    if (executable) {
        QFile::setPermissions(
            path,
            QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner |
                QFileDevice::ReadGroup | QFileDevice::ExeGroup | QFileDevice::ReadOther |
                QFileDevice::ExeOther);
    }
    return true;
}

bool
installLinuxIcon()
{
    QString const dest = linuxIconInstallPath();
    QFileInfo const fi(dest);
    if (!QDir().mkpath(fi.absolutePath())) {
        return false;
    }
    QFile src(QStringLiteral(":/icons/qpdf-squeeze.png"));
    if (!src.open(QIODevice::ReadOnly)) {
        return false;
    }
    QFile dst(dest);
    if (!dst.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    dst.write(src.readAll());
    dst.close();
    return true;
}

#endif

} // namespace

bool
ContextMenuInstaller::isSupported()
{
#if defined(Q_OS_WIN) || defined(Q_OS_LINUX)
    return true;
#else
    return false;
#endif
}

bool
ContextMenuInstaller::isInstalled()
{
#ifdef Q_OS_WIN
    HKEY key = nullptr;
    LONG const rc = RegOpenKeyExW(HKEY_CURRENT_USER, kWinBaseSubKey, 0, KEY_READ, &key);
    if (rc == ERROR_SUCCESS) {
        RegCloseKey(key);
        return true;
    }
    return false;
#elif defined(Q_OS_LINUX)
    return QFileInfo::exists(nautilusPythonExtensionPath()) ||
        QFileInfo::exists(nautilusScriptsDirPath()) ||
        QFileInfo::exists(dolphinServiceMenuPath());
#else
    return false;
#endif
}

bool
ContextMenuInstaller::install(QString* message)
{
#ifdef Q_OS_WIN
    QString const exe_path = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
    QString const icon_value = QStringLiteral("\"%1\",0").arg(exe_path);

    // Clean any previous entries first so subkeys stay tidy.
    RegDeleteTreeW(HKEY_CURRENT_USER, kWinBaseSubKey);

    HKEY root_key = nullptr;
    if (RegCreateKeyExW(
            HKEY_CURRENT_USER,
            kWinBaseSubKey,
            0,
            nullptr,
            REG_OPTION_NON_VOLATILE,
            KEY_WRITE,
            nullptr,
            &root_key,
            nullptr) != ERROR_SUCCESS) {
        if (message != nullptr) {
            *message = QStringLiteral("Failed to write Windows Registry key under HKCU.");
        }
        return false;
    }

    bool ok = regSetString(root_key, L"MUIVerb", QStringLiteral("Compress with QPDF Squeeze")) &&
        regSetString(root_key, L"Icon", icon_value) &&
        regSetString(root_key, L"SubCommands", QString()) &&
        regSetString(root_key, L"MultiSelectModel", QStringLiteral("Player"));
    RegCloseKey(root_key);

    if (!ok) {
        if (message != nullptr) {
            *message = QStringLiteral("Failed to configure root context menu values.");
        }
        return false;
    }

    for (auto const& entry: kMenuEntries) {
        QString const entry_key_path = QString::fromWCharArray(kWinBaseSubKey) +
            QStringLiteral("\\shell\\") + QString::fromLatin1(entry.id);
        HKEY item_key = nullptr;
        if (RegCreateKeyExW(
                HKEY_CURRENT_USER,
                entry_key_path.toStdWString().c_str(),
                0,
                nullptr,
                REG_OPTION_NON_VOLATILE,
                KEY_WRITE,
                nullptr,
                &item_key,
                nullptr) != ERROR_SUCCESS) {
            ok = false;
            break;
        }
        ok = ok && regSetString(item_key, L"MUIVerb", QString::fromLatin1(entry.label));
        ok = ok && regSetString(item_key, L"Icon", icon_value);
        ok = ok && regSetString(item_key, L"MultiSelectModel", QStringLiteral("Player"));
        if (entry.separator_before) {
            // ECF_SEPARATORBEFORE (0x20) inserts a visual divider before "Custom Options..."
            ok = ok && regSetDword(item_key, L"CommandFlags", 0x20U);
        }
        RegCloseKey(item_key);

        QString const cmd_key_path = entry_key_path + QStringLiteral("\\command");
        HKEY cmd_key = nullptr;
        if (RegCreateKeyExW(
                HKEY_CURRENT_USER,
                cmd_key_path.toStdWString().c_str(),
                0,
                nullptr,
                REG_OPTION_NON_VOLATILE,
                KEY_WRITE,
                nullptr,
                &cmd_key,
                nullptr) != ERROR_SUCCESS) {
            ok = false;
            break;
        }
        QString const cmd_line = QStringLiteral("\"%1\" %2 \"%3\"")
                                     .arg(exe_path, QString::fromLatin1(entry.args), QStringLiteral("%1"));
        ok = ok && regSetString(cmd_key, nullptr, cmd_line);
        RegCloseKey(cmd_key);
    }

    if (!ok) {
        RegDeleteTreeW(HKEY_CURRENT_USER, kWinBaseSubKey);
        if (message != nullptr) {
            *message = QStringLiteral("Failed to write one or more submenu registry entries.");
        }
        return false;
    }

    if (message != nullptr) {
        *message = QStringLiteral(
            "Windows Explorer right-click submenu installed (for current user).\n"
            "Right-click 1 or more PDF files -> \"Compress with QPDF Squeeze\" "
            "(on Windows 11, open \"Show more options\" or press Shift+F10).");
    }
    return true;

#elif defined(Q_OS_LINUX)
    QString const exe = linuxExecutablePath();
    QString const quoted_exe = shellSingleQuote(exe);
    installLinuxIcon();
    QString const icon_path = linuxIconInstallPath();

    // 1. Nautilus (GNOME Files):
    // Prefer native nautilus-python extension (top-level right-click submenu for PDFs only);
    // fall back to Nautilus Scripts if libnautilus-python.so is not installed.
    bool ok = true;
    bool const use_nautilus_python = hasNautilusPythonExtensionSupport();
    QString const nautilus_dir = nautilusScriptsDirPath();
    if (use_nautilus_python) {
        QDir(nautilus_dir).removeRecursively();
        QString const py_ext =
            QStringLiteral(
                "# SPDX-License-Identifier: Apache-2.0\n"
                "# QPDF Squeeze right-click context menu extension for GNOME Files (Nautilus)\n"
                "import os\n"
                "import subprocess\n"
                "import gi\n"
                "\n"
                "for _ver in (\"4.1\", \"4.0\"):\n"
                "    try:\n"
                "        gi.require_version(\"Nautilus\", _ver)\n"
                "        break\n"
                "    except ValueError:\n"
                "        pass\n"
                "\n"
                "from gi.repository import GObject, Nautilus\n"
                "\n"
                "EXE_PATH = %1\n"
                "\n"
                "MENU_ITEMS = (\n"
                "    (\"lossless\", \"Lossless (Original Resolution)\", [\"--quick\", \"--mode\", \"lossless\"]),\n"
                "    (\"res75\", \"75%% Resolution (High)\", [\"--quick\", \"--mode\", \"downsample\", \"--resolution\", \"75\"]),\n"
                "    (\"res50\", \"50%% Resolution (Balanced)\", [\"--quick\", \"--mode\", \"downsample\", \"--resolution\", \"50\"]),\n"
                "    (\"res25\", \"25%% Resolution (Smallest)\", [\"--quick\", \"--mode\", \"downsample\", \"--resolution\", \"25\"]),\n"
                "    (\"custom\", \"Custom Options...\", [\"--mode\", \"downsample\", \"--custom\"]),\n"
                ")\n"
                "\n"
                "\n"
                "class QpdfSqueezeMenuProvider(GObject.GObject, Nautilus.MenuProvider):\n"
                "    def _extract_pdf_paths(self, files):\n"
                "        if not files:\n"
                "            return []\n"
                "        paths = []\n"
                "        for f in files:\n"
                "            if f.is_directory():\n"
                "                return []\n"
                "            loc = f.get_location()\n"
                "            path = loc.get_path() if loc else None\n"
                "            if not path:\n"
                "                return []\n"
                "            mime = f.get_mime_type() or \"\"\n"
                "            if mime == \"application/pdf\" or path.lower().endswith(\".pdf\"):\n"
                "                paths.append(path)\n"
                "            else:\n"
                "                return []\n"
                "        return paths\n"
                "\n"
                "    def _on_activate(self, _menu, args, pdf_paths):\n"
                "        if not os.path.exists(EXE_PATH):\n"
                "            return\n"
                "        subprocess.Popen(\n"
                "            [EXE_PATH, *args, *pdf_paths],\n"
                "            stdout=subprocess.DEVNULL,\n"
                "            stderr=subprocess.DEVNULL,\n"
                "            start_new_session=True,\n"
                "        )\n"
                "\n"
                "    def get_file_items(self, files):\n"
                "        pdf_paths = self._extract_pdf_paths(files)\n"
                "        if not pdf_paths:\n"
                "            return []\n"
                "\n"
                "        top = Nautilus.MenuItem(\n"
                "            name=\"QpdfSqueeze::Root\",\n"
                "            label=\"Compress PDF (QPDF Squeeze)\",\n"
                "            tip=\"Compress selected PDF file(s) with QPDF Squeeze\",\n"
                "            icon=\"qpdf-squeeze\",\n"
                "        )\n"
                "        submenu = Nautilus.Menu()\n"
                "        for item_id, label, args in MENU_ITEMS:\n"
                "            item = Nautilus.MenuItem(\n"
                "                name=f\"QpdfSqueeze::{item_id}\",\n"
                "                label=label,\n"
                "                tip=label,\n"
                "            )\n"
                "            item.connect(\"activate\", self._on_activate, args, pdf_paths)\n"
                "            submenu.append_item(item)\n"
                "        top.set_submenu(submenu)\n"
                "        return [top]\n")
                .arg(pythonStringLiteral(exe));
        // QString::arg does not touch '%%' -> replace '%%' with '%' for display labels.
        QString fixed_py = py_ext;
        fixed_py.replace(QStringLiteral("%%"), QStringLiteral("%"));
        ok = ok && writeTextFile(nautilusPythonExtensionPath(), fixed_py, false);
    } else {
        QFile::remove(nautilusPythonExtensionPath());
        QDir(nautilus_dir).removeRecursively();
        ok = ok && QDir().mkpath(nautilus_dir);
        for (auto const& entry: kMenuEntries) {
            QString const script_path =
                QDir(nautilus_dir).filePath(QString::fromLatin1(entry.nautilus_name));
            QString const script =
                QStringLiteral(
                    "#!/usr/bin/env bash\n"
                    "PDFS=()\n"
                    "if [[ -n \"${NAUTILUS_SCRIPT_SELECTED_FILE_PATHS:-}\" ]]; then\n"
                    "  while IFS= read -r f; do\n"
                    "    if [[ -n \"$f\" ]]; then\n"
                    "      PDFS+=(\"$f\")\n"
                    "    fi\n"
                    "  done <<< \"$NAUTILUS_SCRIPT_SELECTED_FILE_PATHS\"\n"
                    "else\n"
                    "  PDFS=(\"$@\")\n"
                    "fi\n"
                    "if [[ ${#PDFS[@]} -gt 0 ]]; then\n"
                    "  nohup %1 %2 \"${PDFS[@]}\" >/dev/null 2>&1 &\n"
                    "fi\n")
                    .arg(quoted_exe, QString::fromLatin1(entry.args));
            ok = ok && writeTextFile(script_path, script, true);
        }
    }

    // 2. Dolphin (KDE) native cascading service menu
    QString dolphin_desktop = QStringLiteral(
        "[Desktop Entry]\n"
        "Type=Service\n"
        "MimeType=application/pdf;\n"
        "X-KDE-Submenu=Compress with QPDF Squeeze\n"
        "Icon=%1\n"
        "Actions=01_lossless;02_75;03_50;04_25;05_custom;\n\n")
                                  .arg(icon_path);
    for (auto const& entry: kMenuEntries) {
        dolphin_desktop += QStringLiteral(
                               "[Desktop Action %1]\n"
                               "Name=%2\n"
                               "Icon=%3\n"
                               "Exec=\"%4\" %5 %F\n\n")
                               .arg(
                                   QString::fromLatin1(entry.id),
                                   QString::fromLatin1(entry.label),
                                   icon_path,
                                   exe,
                                   QString::fromLatin1(entry.args));
    }
    ok = ok && writeTextFile(dolphinServiceMenuPath(), dolphin_desktop, true);

    // 3. Nemo (Cinnamon) right-click actions
    QString const nemo_dir = nemoActionsDirPath();
    if (QFileInfo::exists(QStandardPaths::findExecutable(QStringLiteral("nemo"))) ||
        QFileInfo::exists(nemo_dir)) {
        for (auto const& entry: kMenuEntries) {
            QString const action_path =
                QDir(nemo_dir).filePath(QStringLiteral("qpdf-squeeze-%1.nemo_action")
                                            .arg(QString::fromLatin1(entry.id)));
            QString const action_content =
                QStringLiteral(
                    "[Nemo Action]\n"
                    "Name=Compress with QPDF Squeeze - %1\n"
                    "Comment=Compress selected PDF files using QPDF Squeeze\n"
                    "Exec=\"%2\" %3 %F\n"
                    "Icon-Name=qpdf-squeeze\n"
                    "Selection=any\n"
                    "Extensions=pdf;\n"
                    "Quote=double\n")
                    .arg(QString::fromLatin1(entry.label), exe, QString::fromLatin1(entry.args));
            ok = ok && writeTextFile(action_path, action_content, false);
        }
    }

    // 4. Standard XDG desktop entry (Open With + desktop launcher)
    QString const desktop_entry =
        QStringLiteral(
            "[Desktop Entry]\n"
            "Type=Application\n"
            "Name=QPDF Squeeze\n"
            "GenericName=PDF Compressor\n"
            "Comment=Lossless and resolution-aware PDF compression powered by qpdf\n"
            "Exec=\"%1\" %F\n"
            "Icon=%2\n"
            "Terminal=false\n"
            "Categories=Office;Utility;\n"
            "MimeType=application/pdf;\n")
            .arg(exe, icon_path);
    ok = ok && writeTextFile(linuxDesktopEntryPath(), desktop_entry, false);

    if (!ok) {
        if (message != nullptr) {
            *message = QStringLiteral("Failed to write one or more Linux context menu files.");
        }
        return false;
    }

    // Reload Nautilus daemon if present so new extension/scripts appear immediately.
    if (!QStandardPaths::findExecutable(QStringLiteral("nautilus")).isEmpty()) {
        QProcess::execute(QStringLiteral("nautilus"), {QStringLiteral("-q")});
    }

    if (message != nullptr) {
        if (use_nautilus_python) {
            *message = QStringLiteral(
                "Linux file manager context menu installed!\n\n"
                "• Nautilus (Files): Right-click 1 or more PDFs -> Compress PDF (QPDF Squeeze)\n"
                "• Dolphin (KDE): Right-click 1 or more PDFs -> Compress with QPDF Squeeze\n"
                "• Desktop / Open With: QPDF Squeeze registered in your user applications.");
        } else {
            *message = QStringLiteral(
                "Linux file manager context menu installed!\n\n"
                "• Nautilus (Files): Right-click 1 or more PDFs -> Scripts -> Compress with QPDF Squeeze\n"
                "• Dolphin (KDE): Right-click 1 or more PDFs -> Compress with QPDF Squeeze\n"
                "• Desktop / Open With: QPDF Squeeze registered in your user applications.");
        }
    }
    return true;

#else
    if (message != nullptr) {
        *message = QStringLiteral("Context menu integration is only available on Windows and Linux.");
    }
    return false;
#endif
}

bool
ContextMenuInstaller::uninstall(QString* message)
{
#ifdef Q_OS_WIN
    LONG const rc = RegDeleteTreeW(HKEY_CURRENT_USER, kWinBaseSubKey);
    if (rc != ERROR_SUCCESS && rc != ERROR_FILE_NOT_FOUND) {
        if (message != nullptr) {
            *message = QStringLiteral("Failed to remove Windows Registry context menu key.");
        }
        return false;
    }
    if (message != nullptr) {
        *message = QStringLiteral("Windows Explorer context menu removed.");
    }
    return true;

#elif defined(Q_OS_LINUX)
    QFile::remove(nautilusPythonExtensionPath());
    QDir(nautilusScriptsDirPath()).removeRecursively();
    QFile::remove(dolphinServiceMenuPath());
    QFile::remove(linuxDesktopEntryPath());
    QFile::remove(linuxIconInstallPath());
    QDir const nemo_dir(nemoActionsDirPath());
    for (auto const& entry: kMenuEntries) {
        QFile::remove(nemo_dir.filePath(
            QStringLiteral("qpdf-squeeze-%1.nemo_action").arg(QString::fromLatin1(entry.id))));
    }
    if (!QStandardPaths::findExecutable(QStringLiteral("nautilus")).isEmpty()) {
        QProcess::execute(QStringLiteral("nautilus"), {QStringLiteral("-q")});
    }
    if (message != nullptr) {
        *message = QStringLiteral("Linux file manager context menu entries removed.");
    }
    return true;

#else
    if (message != nullptr) {
        *message = QStringLiteral("Context menu integration is not supported on this OS.");
    }
    return false;
#endif
}

QString
ContextMenuInstaller::platformHelpText()
{
#ifdef Q_OS_WIN
    return QStringLiteral(
        "Adds a cascading \"Compress with QPDF Squeeze\" submenu when you right-click one or "
        "multiple PDF files in Windows Explorer (no administrator privileges required).\n\n"
        "Submenu options:\n"
        "• Lossless (Original Resolution)\n"
        "• 75% Resolution (High)\n"
        "• 50% Resolution (Balanced)\n"
        "• 25% Resolution (Smallest)\n"
        "• Custom Options...\n\n"
        "Note: On Windows 11, classic Explorer submenus appear under \"Show more options\" "
        "(Shift+F10). Multi-file selections are automatically combined into one batch window.");
#elif defined(Q_OS_LINUX)
    if (hasNautilusPythonExtensionSupport()) {
        return QStringLiteral(
            "Installs a native top-level right-click submenu for GNOME Files (Nautilus), "
            "Dolphin, and Nemo with single & multi-file PDF support.\n\n"
            "Right-click 1 or more PDF files -> \"Compress PDF (QPDF Squeeze)\":\n"
            "• Lossless (Original Resolution)\n"
            "• 75% Resolution (High)\n"
            "• 50% Resolution (Balanced)\n"
            "• 25% Resolution (Smallest)\n"
            "• Custom Options...");
    }
    return QStringLiteral(
        "Installs user-level right-click submenu entries for Linux file managers "
        "(Nautilus / Files, Dolphin, and Nemo) with multi-file selection support.\n\n"
        "Submenu options:\n"
        "• Lossless (Original Resolution)\n"
        "• 75% Resolution (High)\n"
        "• 50% Resolution (Balanced)\n"
        "• 25% Resolution (Smallest)\n"
        "• Custom Options...\n\n"
        "In GNOME Files (Nautilus), right-click 1 or more PDFs -> Scripts -> "
        "Compress with QPDF Squeeze.");
#else
    return QStringLiteral("Context menu integration is supported on Windows and Linux.");
#endif
}

} // namespace qpdf_squeeze
