#include "DeviceCenterController.h"
#include "DeviceBackend.h"
#include <QJsonDocument>
#include <QJsonArray>
#include "I18nManager.h"
#include "sony/core/DeviceService.h"
#include "sony/core/IpcProtocol.h"
#include "sony/protocol/DeviceProfileRegistry.h"
#include "sony/protocol/EqualizerPresets.h"
#include "sony/transport/PlatformTransport.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QDateTime>
#include <QFileInfo>
#include <QSettings>
#include <QLocale>
#include <QSemaphore>
#include <QStandardPaths>
#include <QTextStream>
#include <QUrl>
#include <QVariantMap>
#include <algorithm>
#include <sstream>

namespace sony::devicecenter {

DeviceCenterController::DeviceCenterController(QObject* parent, std::shared_ptr<core::IDeviceService> service)
    : QObject(parent) {
    QSettings settings("SonyBridge", "SonyDeviceCenter");
    const auto locale = QLocale::system();
    const bool simplified = locale.language() == QLocale::Chinese &&
                            locale.script() == QLocale::SimplifiedHanScript;
    _currentLanguage = settings.value("language", simplified ? "zh_CN" : "en").toString();
    _backend = new DeviceBackend(std::move(service));
    _backend->moveToThread(&_worker);
    connect(&_worker, &QThread::started, _backend, &DeviceBackend::start);
    connect(&_worker, &QThread::finished, _backend, &QObject::deleteLater);
    connect(_backend, &DeviceBackend::snapshotReady, this, [this](const QByteArray& data, quint64 generation) {
        if (generation == _generation) _applySnapshot(data);
    });
    connect(_backend, &DeviceBackend::devicesReady, this, [this](const QByteArray& data) {
        _pairedDevices = QJsonDocument::fromJson(data).array().toVariantList();
        emit pairedDevicesChanged();
    });
    connect(_backend, &DeviceBackend::error, this, [this](const QString& error, quint64 generation) {
        if (generation == _generation) { _lastError = error; emit stateChanged(); }
    });
    connect(_backend, &DeviceBackend::completed, this, [this](quint64 generation) {
        if (generation == _generation) { _busy = false; emit stateChanged(); }
    });
    _worker.start();
}
DeviceCenterController::~DeviceCenterController() {
    _backend->requestStop();
    QSemaphore stopped;
    QMetaObject::invokeMethod(_backend, [this, &stopped] { _backend->shutdown(); stopped.release(); }, Qt::QueuedConnection);
    // Repeat cancellation to cover a native operation that starts between the
    // stop request and the worker observing it. No GUI events are re-entered.
    while (!stopped.tryAcquire(1, 20)) _backend->cancelPending();
    _worker.quit(); _worker.wait();
}
void DeviceCenterController::_send(const QString& method, const QJsonObject& params) {
    if (_busy && method != "disconnect") return;
    if (method == "disconnect") _backend->cancelPending();
    _busy = true; _lastError.clear(); const auto generation = ++_generation;
    emit stateChanged();
    const auto bytes = QJsonDocument(QJsonObject{{"method",method},{"params",params}}).toJson(QJsonDocument::Compact);
    QMetaObject::invokeMethod(_backend, [backend = _backend, bytes, generation] { backend->command(bytes, generation); }, Qt::QueuedConnection);
}
void DeviceCenterController::EarHistory::observe(bool offline, bool confirmed, int level, qint64 now) {
    if (offline) {
        if (!offlineAt && last >= 0) {
            before = last;
            after = -1;
            offlineAt = now;
            returnedAt = 0;
        }
        return;
    }
    if (!confirmed || level < 0 || level > 100) return;
    if (offlineAt) {
        after = level;
        returnedAt = now;
        offlineAt = 0;
    } else if (returnedAt && now - returnedAt < 15000) {
        // A first post-reconnect packet can still carry the previous level.
        after = level;
    }
    last = level;
}

QVariantMap DeviceCenterController::EarHistory::present(qint64 now) const {
    const bool recent = returnedAt > 0 && now - returnedAt < 5*60*1000;
    return {{"before", offlineAt || recent ? before : -1}, {"after", recent ? after : -1}};
}

void DeviceCenterController::_applySnapshot(const QByteArray& data) {
    const auto s = QJsonDocument::fromJson(data).object();
    const auto now = QDateTime::currentMSecsSinceEpoch();
    const bool wasConnected = _connected;
    _connected = s.value("connected").toBool();
    _connectionState = s.value("connectionState").toString("disconnected");
    if (s.contains("name")) _deviceName = s.value("name").toString();
    if (s.contains("address")) _deviceAddress = s.value("address").toString();
    if (!_deviceAddress.isEmpty() && _deviceAddress != _historyAddress) {
        _leftHistory = {}; _rightHistory = {};
        _historyAddress = _deviceAddress;
    }
    if (wasConnected != _connected) _lastError.clear();
    const auto features = s.value("features").toObject();
    _features = features.toVariantMap();
    _capabilities = s.value("capabilities").toObject();
    _refreshingState = false;
    auto usable = [&](const char* feature) {
        if (!_connected) return false;
        const auto status = features.value(feature).toObject();
        const auto state = status.value("availability").toString();
        if (state == "valid") return true;
        if (!wfXm6()) return false;
        if (state == "unknown") _refreshingState = true;
        if (state != "stale") return false;
        // A single missed read need not erase the previous value. Label
        // the cached value and expire it even if the socket remains open.
        _refreshingState = true;
        const qint64 age = now - status.value("lastSuccessMs").toInteger();
        return age >= 0 && age <= 18000;
    };
    const auto battery = s.value("battery").toObject();
    const bool usablePower = usable("battery");
    const auto status = features.value("battery").toObject();
    const bool fresh = usablePower && status.value("availability").toString() == "valid";
    auto percent = [&](const char* field) {
        const int value = battery.value(field).toInt(-1);
        return usablePower && value >= 0 && value <= 100 ? value : -1;
    };
    _batteryLevel = percent("main");
    _batteryLeft = percent("left");
    _batteryRight = percent("right");
    _batteryCase = percent("case");
    _isCharging = fresh && battery.value("charging").toBool();
    _caseCharging = fresh && battery.value("caseCharging").toBool();
    _powerInfo.clear();
    if (wfXm6()) {
        auto ear = [&](const char* conn, const char* charge, int value, EarHistory& history) {
            const auto link = battery.value(conn);
            const bool offline = fresh && link.isBool() && !link.toBool();
            const bool online = fresh && link.toBool();
            history.observe(offline || !_connected, online, value, now);
            auto m = history.present(now);
            m["link"] = offline ? "offline" : online ? "online" : "unknown";
            m["charge"] = fresh ? battery.value(charge).toString("unknown") : QString("unknown");
            return m;
        };
        const auto stamp = status.value("lastSuccessMs").toInteger();
        _powerInfo["left"] = ear("leftConnected", "leftCharge", _batteryLeft, _leftHistory);
        _powerInfo["right"] = ear("rightConnected", "rightCharge", _batteryRight, _rightHistory);
        _powerInfo["caseCharge"] = fresh ? battery.value("caseCharge").toString("unknown") : QString("unknown");
        _powerInfo["time"] = usablePower && stamp > 0 ?
            QDateTime::fromMSecsSinceEpoch(stamp).toString("HH:mm:ss") : QString{};
        _powerInfo["fresh"] = fresh;
        _powerInfo["gap"] = fresh && _batteryLeft >= 0 && _batteryRight >= 0 &&
            battery.value("leftConnected").toBool() && battery.value("rightConnected").toBool()
            ? std::abs(_batteryLeft - _batteryRight) : -1;
    }
    const auto nc = s.value("noiseControl").toObject();
    _noiseControlMode = usable("noiseControl") ? nc.value("mode").toString("unknown") : "unknown";
    _ambientLevel = nc.value("ambientLevel").toInt(); _focusOnVoice = nc.value("focusOnVoice").toBool();
    if (_ambientLevel > 0 && _ambientLevel <= 20) _lastAmbientLevel = _ambientLevel;
    const auto eq = s.value("equalizer").toObject();
    const bool validEq = usable("equalizer");
    _equalizerPreset = validEq ? eq.value("preset").toInt() : -1;
    _equalizerPresetName = validEq ? eq.value("presetName").toString() : "Unknown";
    _clearBass = validEq ? eq.value("clearBass").toInt() : 0;
    _equalizerBands = validEq ? eq.value("bands").toArray().toVariantList() : QVariantList{};
    _dsee = _connected && s.value("dsee").toBool();
    _speakToChat = _connected && s.value("speakToChat").toBool();
    _adaptiveVolume = _connected && s.value("adaptiveVolume").toBool();
    _autoPowerOff = s.value("autoPowerOff").toInt();
    _firmware = usable("firmware") ? s.value("firmware").toString() : QString{};
    _codec = usable("codec") ? s.value("codec").toString("Unknown") : "Unknown";
    emit stateChanged(); emit capabilitiesChanged();
}

QString DeviceCenterController::deviceName() const { return _deviceName; }
QString DeviceCenterController::deviceAddress() const { return _deviceAddress; }
bool DeviceCenterController::isConnected() const { return _connected; }
int DeviceCenterController::batteryLevel() const { return _batteryLevel; }
bool DeviceCenterController::isCharging() const { return _isCharging; }
QString DeviceCenterController::noiseControlMode() const { return _noiseControlMode; }
int DeviceCenterController::ambientLevel() const { return _ambientLevel; }
bool DeviceCenterController::focusOnVoice() const { return _focusOnVoice; }
int DeviceCenterController::equalizerPreset() const { return _equalizerPreset; }
QString DeviceCenterController::equalizerPresetName() const { return _equalizerPresetName; }
int DeviceCenterController::clearBass() const { return _clearBass; }
QVariantList DeviceCenterController::equalizerBands() const { return _equalizerBands; }
bool DeviceCenterController::dsee() const { return _dsee; }
bool DeviceCenterController::speakToChat() const { return _speakToChat; }
bool DeviceCenterController::adaptiveVolume() const { return _adaptiveVolume; }
int DeviceCenterController::autoPowerOff() const { return _autoPowerOff; }

QString DeviceCenterController::heroImagePath() const {
    QString lower = _deviceName.toLower();
    if (lower.contains("wf") && lower.contains("xm6")) {
        return "resources/devices/wf-1000xm6.png";
    } else if (lower.contains("wf") && lower.contains("xm5")) {
        return "resources/devices/wf-1000xm5.png";
    } else if (lower.contains("wf") && lower.contains("xm4")) {
        return "resources/devices/wf-1000xm4.png";
    } else if (lower.contains("wf") && lower.contains("xm3")) {
        return "resources/devices/wf-1000xm3.png";
    } else if (lower.contains("xm6")) {
        return "resources/devices/wh-1000xm6.png";
    } else if (lower.contains("xm5")) {
        return "resources/devices/wh-1000xm5.png";
    } else if (lower.contains("xm4")) {
        return "resources/devices/wh-1000xm4.png";
    } else if (lower.contains("xm3")) {
        return "resources/devices/wh-1000xm3.png";
    } else if (lower.contains("ch720")) {
        return "resources/devices/wh-ch720n.png";
    } else if (lower.contains("linkbuds")) {
        return "resources/devices/linkbuds-s.png";
    }
    return "resources/devices/wh-1000xm5.png";
}

bool DeviceCenterController::hasAnc() const { return _capabilities.value("anc").toBool(); }

bool DeviceCenterController::hasAmbient() const { return _capabilities.value("ambient").toBool(); }

bool DeviceCenterController::hasEqualizer() const { return _capabilities.value("equalizer").toBool(); }

bool DeviceCenterController::hasClearBass() const { return _capabilities.value("clearBass").toBool(); }

bool DeviceCenterController::tenBandEqualizer() const { return _capabilities.value("tenBandEqualizer").toBool(); }

bool DeviceCenterController::hasDsee() const { return _capabilities.value("dsee").toBool(); }

bool DeviceCenterController::hasSpeakToChat() const { return _capabilities.value("speakToChat").toBool(); }

bool DeviceCenterController::hasAdaptiveVolume() const { return _capabilities.value("adaptiveVolume").toBool(); }

QVariantList DeviceCenterController::pairedDevices() const { return _pairedDevices; }

void DeviceCenterController::setAnc(bool enabled) { _send("anc", {{"enabled",enabled}}); }
void DeviceCenterController::setAmbient(int level, bool voice) {
    if (level < 1 || level > 20) level = _lastAmbientLevel;
    _lastAmbientLevel = level;
    _send("ambient", {{"level",level},{"focusOnVoice",voice}});
}
void DeviceCenterController::setNoiseControlOff() { setAnc(false); }
void DeviceCenterController::setEqualizerPreset(int preset) { _send("eqPreset", {{"preset",preset}}); }
void DeviceCenterController::setEqualizerCustom(int bass, const QVariantList& bands) {
    _send("eqCustom", {{"clearBass",bass},{"bands",QJsonArray::fromVariantList(bands)}});
}
void DeviceCenterController::setDsee(bool enabled) { _send("dsee", {{"enabled",enabled}}); }
void DeviceCenterController::setSpeakToChat(bool enabled) { _send("speakToChat", {{"enabled",enabled}}); }
void DeviceCenterController::setAdaptiveVolume(bool enabled) { _send("adaptiveVolume", {{"enabled",enabled}}); }
void DeviceCenterController::setAutoPowerOff(int index) { _send("autoPowerOff", {{"index",index}}); }
void DeviceCenterController::connectDevice(const QString& address, const QString& name) { _send("connect", {{"address",address},{"name",name}}); }
void DeviceCenterController::disconnectDevice() { _send("disconnect"); }
void DeviceCenterController::refreshDiscoveredDevices() {
    QMetaObject::invokeMethod(_backend, &DeviceBackend::discover, Qt::QueuedConnection);
}

bool DeviceCenterController::autostart() const {
#if defined(Q_OS_LINUX)
    QString autostartDir = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/autostart";
    QString desktopFile = autostartDir + "/sony-device-center.desktop";
    return QFileInfo::exists(desktopFile);
#elif defined(Q_OS_WIN)
    QSettings bootSettings("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run", QSettings::NativeFormat);
    return bootSettings.contains("SonyDeviceCenter");
#else
    return false;
#endif
}

void DeviceCenterController::setAutostart(bool enable) {
#if defined(Q_OS_LINUX)
    QString autostartDir = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/autostart";
    QString desktopFile = autostartDir + "/sony-device-center.desktop";
    if (enable) {
        QDir().mkpath(autostartDir);
        QFile file(desktopFile);
        if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
            QTextStream out(&file);
            out << "[Desktop Entry]\n";
            out << "Type=Application\n";
            out << "Name=Sony Device Center\n";
            out << "Comment=Unofficial open-source companion for Sony WH/WF/LinkBuds audio devices\n";
            out << "Exec=" << QCoreApplication::applicationFilePath() << "\n";
            out << "Icon=sony-device-center\n";
            out << "Terminal=false\n";
            out << "Categories=Audio;AudioVideo;Settings;\n";
            out << "X-GNOME-Autostart-enabled=true\n";
        }
    } else {
        QFile::remove(desktopFile);
    }
#elif defined(Q_OS_WIN)
    QSettings bootSettings("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run", QSettings::NativeFormat);
    if (enable) {
        QString appPath = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
        bootSettings.setValue("SonyDeviceCenter", "\"" + appPath + "\"");
    } else {
        bootSettings.remove("SonyDeviceCenter");
    }
#endif
    emit autostartChanged();
}

QString DeviceCenterController::appVersion() const {
    return QCoreApplication::applicationVersion();
}

QString DeviceCenterController::currentLanguage() const {
    return _currentLanguage;
}

QVariantList DeviceCenterController::availableLanguages() const {
    return I18nManager::instance().availableLanguages();
}

void DeviceCenterController::setLanguage(const QString& langCode) {
    if (_currentLanguage != langCode) {
        _currentLanguage = langCode;
        QSettings settings("SonyBridge", "SonyDeviceCenter");
        settings.setValue("language", langCode);
        emit languageChanged();
    }
}

QString DeviceCenterController::t(const QString& key) const {
    return I18nManager::instance().translate(key, _currentLanguage);
}

void DeviceCenterController::openUrl(const QString& url) {
    QDesktopServices::openUrl(QUrl(url));
}

} // namespace sony::devicecenter
