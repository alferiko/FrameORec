#pragma once
#include "panel.hpp"

namespace rec::ui {
using foc::Language;
inline constexpr std::array<const char*, 3> languages{"RU","EN","DE"};

// Keep messages language-independent until paint time, even during recording.
struct Text {
    const char *ru, *en, *de;
    constexpr const char* operator()(Language l) const {
        return l==Language::de ? de : l==Language::en ? en : ru;
    }
    bool empty() const { return ru==nullptr; }
};

inline constexpr Text noMirror{"Нет зеркала SteamVR", "SteamVR mirror unavailable", "Kein SteamVR-Spiegelbild"};
inline constexpr Text noHardware{"Кодировщик Iris недоступен", "Iris encoder unavailable", "Iris-Encoder nicht verfügbar"};
inline constexpr Text noTools{"Нужны FFmpeg и FFprobe", "FFmpeg and FFprobe required", "FFmpeg und FFprobe fehlen"};
inline constexpr Text noSpace{"Проверьте папку и место на диске", "Check the folder and free space", "Ordner und Speicherplatz prüfen"};
inline constexpr Text noAudio{"Нет системного звука", "System audio unavailable", "Kein Systemton"};
inline constexpr Text interrupted{"Запись прервана · проверьте MKV", "Recording interrupted · Check the MKV", "Aufnahme abgebrochen · MKV prüfen"};
inline constexpr Text noFrames{"Нет видеокадров в файле", "No video frames in file", "Keine Videobilder in der Datei"};
inline constexpr Text checkCodec{"Проверьте шлем и кодек", "Check the headset and codec", "Headset und Codec prüfen"};
inline constexpr Text cannotStart{"Не удалось запустить запись", "Could not start recording", "Aufnahmestart fehlgeschlagen"};
inline constexpr Text noPipe{"Нет канала записи", "Recording channel unavailable", "Aufnahmekanal nicht verfügbar"};
inline constexpr Text noPython{"Не найден Python 3", "Python 3 not found", "Python 3 nicht gefunden"};
inline constexpr Text noMic{"Нет сигнала микрофона", "No microphone signal", "Kein Mikrofonsignal"};
inline constexpr Text lowSpace{"Мало места · запись остановлена", "Low disk space · Recording stopped", "Zu wenig Speicher · Aufnahme gestoppt"};
inline constexpr Text limit{"Проверьте лимит Discord", "Check the Discord size limit", "Discord-Größenlimit prüfen"};
inline constexpr Text mkvOnly{"Сохранён только MKV", "Only MKV saved", "Nur MKV gespeichert"};
inline constexpr Text cancelled{"Запуск отменён", "Start cancelled", "Start abgebrochen"};
inline constexpr Text saved{"Видео сохранено", "Video saved", "Video gespeichert"};
inline constexpr Text died{"Процесс записи прерван", "Recording process stopped", "Aufnahmeprozess unterbrochen"};
inline constexpr Text timeout{"Нет ответа от кодировщика", "Encoder not responding", "Encoder reagiert nicht"};
inline constexpr Text noFolder{"Папка недоступна", "Folder unavailable", "Ordner nicht verfügbar"};
inline constexpr Text noAccess{"Нет доступа для записи", "No write access", "Kein Schreibzugriff"};
inline constexpr Text noConfig{"Не удалось сохранить настройки", "Could not save settings", "Einstellungen nicht gespeichert"};
inline constexpr Text starting{"Запуск…", "Starting…", "Startet…"};
inline constexpr Text recording{"Идёт запись", "Recording", "Aufnahme läuft"};
inline constexpr Text saving{"Сохранение…", "Saving…", "Speichert…"};
inline constexpr Text exporting{"Экспорт…", "Exporting…", "Exportiert…"};
inline constexpr Text failed{"Ошибка записи", "Recording error", "Aufnahmefehler"};
inline constexpr Text ready{"Готов к записи", "Ready to record", "Aufnahmebereit"};
inline constexpr Text stop{"Стоп", "Stop", "Stopp"};
inline constexpr Text cancel{"Отмена", "Cancel", "Abbrechen"};
inline constexpr Text record{"Запись", "Record", "Aufnahme"};
inline constexpr Text start{"Начать запись", "Start recording", "Aufnahme starten"};
inline constexpr Text fullScreen{"Весь экран", "Full screen", "Vollbild"};
inline constexpr Text microphone{"Микрофон", "Microphone", "Mikrofon"};
inline constexpr Text wrist{"Панель на руке", "Wrist panel", "Handgelenkpanel"};
inline constexpr Text folder{"Папка для видео", "Video folder", "Videoordner"};
inline constexpr Text quality{"Качество", "Quality", "Qualität"};
inline constexpr Text lowest{"Минимальное", "Lowest", "Sehr niedrig"};
inline constexpr Text low{"Низкое", "Low", "Niedrig"};
inline constexpr Text medium{"Среднее", "Medium", "Mittel"};
inline constexpr Text high{"Высокое", "High", "Hoch"};
inline constexpr Text autoIris{"Авто · Iris", "Auto · Iris", "Auto · Iris"};
inline constexpr Text resolutionLabel{"РАЗРЕШЕНИЕ", "RESOLUTION", "AUFLÖSUNG"};
inline constexpr Text rateLabel{"ЧАСТОТА", "FRAME RATE", "BILDRATE"};
inline constexpr Text encoderLabel{"КОДИРОВЩИК", "ENCODER", "ENCODER"};
inline constexpr Text spaceLabel{"СВОБОДНО", "FREE SPACE", "FREI"};
inline constexpr Text resolution{"Разрешение", "Resolution", "Auflösung"};
inline constexpr Text frequency{"Частота кадров", "Frame rate", "Bildrate"};
inline constexpr Text codec{"Кодировщик", "Encoder", "Encoder"};
inline constexpr Text automatic{"Авто", "Auto", "Auto"};
inline constexpr Text minimum{"Минимум", "Lowest", "Sehr niedrig"};
inline constexpr Text keyframes{"Ключевые кадры", "Keyframe interval", "Keyframe-Abstand"};
inline constexpr Text cpuMode{"Режим CPU", "CPU mode", "CPU-Modus"};
inline constexpr Text game{"Игровой  ·  ядра 4—7", "Gaming  ·  Cores 4–7", "Gaming  ·  Kerne 4–7"};
inline constexpr Text cores{"Все ядра", "All cores", "Alle Kerne"};
inline constexpr Text format{"Сохранение", "Output format", "Dateiformat"};
inline constexpr Text mkv{"Только MKV", "MKV only", "Nur MKV"};
inline constexpr Text discord{"Копия для Discord", "Discord copy", "Discord-Kopie"};
inline constexpr Text off{"Выкл", "Off", "Aus"};
inline constexpr Text locked{"Параметры доступны после завершения записи", "Settings are available when recording ends", "Einstellungen nach Aufnahmeende verfügbar"};
inline constexpr Text notice{"Автосохранение  ·  Системный звук включён  ·  Авто выбирает H.264 Iris, затем x264", "Autosave  ·  System audio on  ·  Auto tries Iris H.264 first, then x264", "Automatisch speichern  ·  Systemton aktiv  ·  Auto nutzt zuerst Iris H.264, dann x264"};
inline constexpr Text homeFolder{"Домашняя", "Home", "Persönlich"};
inline constexpr Text videos{"Видео / FrameORec", "Videos / FrameORec", "Videos / FrameORec"};
inline constexpr Text drives{"Накопители", "Drives", "Laufwerke"};
inline constexpr Text up{"На уровень выше", "Up one level", "Eine Ebene höher"};
inline constexpr Text empty{"Нет вложенных папок", "No subfolders", "Keine Unterordner"};
inline constexpr Text choose{"Сохранять в эту папку", "Save to this folder", "In diesem Ordner speichern"};
inline constexpr Text wait{"Дождитесь окончания записи", "Wait for recording to finish", "Aufnahmeende abwarten"};
inline constexpr Text title{"ЗАПИСЬ VR", "VR RECORDER", "VR-AUFNAHME"};
inline constexpr Text general{"Общие", "General", "Allgemein"};
inline constexpr Text video{"Видео", "Video", "Video"};
inline constexpr Text storage{"Папка", "Folder", "Ordner"};
inline constexpr Text fit{"Посадка", "Wrist fit", "Position"};
inline constexpr Text raise{"Поднимите руку", "Raise your hand", "Hand heben"};
inline constexpr Text resize{"Измените размер", "Adjust size", "Größe und Position"};
inline constexpr Text reposition{"и положение", "and position", "anpassen"};
inline constexpr Text saveFit{"Сохраните", "Save your", "Position"};
inline constexpr Text saveFitEnd{"посадку", "adjustments", "speichern"};
inline constexpr Text discard{"Без сохранения", "Unsaved changes", "Ungespeicherte"};
inline constexpr Text discard2{"изменения отменятся", "are discarded when", "Änderungen werden"};
inline constexpr Text discard3{"при выходе.", "you leave this tab.", "beim Verlassen verworfen."};
inline constexpr Text error{"Ошибка", "Error", "Fehler"};
inline constexpr Text cpuTemp{"ТЕМП. CPU", "CPU TEMP", "CPU-TEMP."};
inline constexpr Text on{"Вкл", "On", "Ein"};
inline constexpr Text gb{"ГБ", "GB", "GB"};
inline constexpr Text tb{"ТБ", "TB", "TB"};
inline constexpr Text mb{"МБ", "MB", "MB"};
inline constexpr Text mbps{"Мбит/с", "Mbps", "Mbit/s"};
inline constexpr Text seconds{"с", "s", "s"};
inline constexpr Text estimate{"Около %d ч %d мин свободно", "About %d h %d min left", "Noch ca. %d Std. %d Min. frei"};
}
