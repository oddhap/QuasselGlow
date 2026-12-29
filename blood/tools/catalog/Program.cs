using System.Text;
using Avalonia.Media;
using QuasselGlow.Appearance;
using QuasselGlow.Localization;

var folder = args[0];
var text = UiTextCatalog.Instance;
string Hex(Color c) => $"0x{c.R:X2}{c.G:X2}{c.B:X2}";
string Name(string key) => "W_" + string.Concat(key.Select((c, i) => i > 0 && char.IsUpper(c) ? "_" + c : c.ToString())).ToUpperInvariant();
string Quote(string s) => s.Replace("\\", "\\\\").Replace("\"", "\\\"").Replace("${", "\\${");

// The wallpaper theme reads the wallpaper on macOS only, so it has no place in this client.
var themes = AppThemeCatalog.ThemeKeys.Where(k => k != AppThemeCatalog.DynamicWallpaperThemeKey).ToArray();
var o = new StringBuilder("/// The colour themes. Written by tools/catalog from the C# app's AppThemeCatalog; do not edit.\nnamespace quasselglow\n\n");
o.Append($"pub const THEME_COUNT: u64 = {themes.Length}\n\npub fn theme_key(theme: u64) -> str {{\n    match theme {{\n");
for (var i = 1; i < themes.Length; i++) o.Append($"        {i} => \"{themes[i]}\"\n");
o.Append($"        _ => \"{themes[0]}\"\n    }}\n}}\n\n/// The name of a theme, as an index into the words.\npub fn theme_word(theme: u64) -> u64 {{\n    match theme {{\n");
for (var i = 1; i < themes.Length; i++) o.Append($"        {i} => {Name(AppThemeCatalog.GetThemeDisplayKey(themes[i]))}\n");
o.Append($"        _ => {Name(AppThemeCatalog.GetThemeDisplayKey(themes[0]))}\n    }}\n}}\n\npub fn look(theme: u64, dark: bool) -> quasselglow.Look {{\n    match theme * 2 + (if dark {{ 1 }} else {{ 0 }}) {{\n");
for (var i = themes.Length * 2 - 1; i >= 0; i--)
{
    var dark = i % 2 == 1;
    var p = AppThemeCatalog.ResolvePalette(themes[i / 2], dark ? "dark" : "light");
    o.Append($"        {(i == 0 ? "_" : i.ToString())} => quasselglow.Look {{ dark: {(dark ? "true" : "false")}, shell: {Hex(p.ShellBg)}, panel: {Hex(p.ShellPanel)}, panel_muted: {Hex(p.ShellPanelMuted)}, edge: {Hex(p.ShellBorder)}, ink: {Hex(p.InkStrong)}, ink_soft: {Hex(p.InkSoft)}, rust: {Hex(p.AccentRust)}, accent: {Hex(p.AccentTeal)}, sky: {Hex(p.AccentSky)}, sand: {Hex(p.AccentSand)}, row: {Hex(p.MessageRowBg)}, row_edge: {Hex(p.MessageRowBorder)}, self_bg: {Hex(p.MessageRowSelfBg)}, self_edge: {Hex(p.MessageRowSelfBorder)}, hot_bg: {Hex(p.MessageRowHighlightBg)}, hot_edge: {Hex(p.MessageRowHighlightBorder)}, status: {Hex(p.MessageRowStatusBg)}, prefix: {Hex(p.BufferPrefixBg)} }}\n");
}
o.Append("    }\n}\n");
File.WriteAllText(Path.Combine(folder, "themes.blood"), o.ToString());

string[] keys =
[
    "Settings", "LanguageLabel", "Connection", "Edit", "Connect", "Disconnect", "EditConnection", "ConnectionEditorSubtitle", "Close",
    "Host", "Port", "Username", "Password", "RememberLogin", "AutoConnectOnStartup", "AutoReconnect", "AllowInsecureTls", "Network",
    "NoNetworkSelected", "NoBufferSelected", "SelectChannelOrQuery", "Hide", "NoneSelected", "JoinOrType", "Send", "ThemeLabel",
    "ThemeModeLabel", "ThemeModeLight", "ThemeModeDark", "Users", "GiveOp", "RemoveOp", "GiveVoice", "RemoveVoice", "Kick", "Ban", "KickBan",
    "MarkAsRead", "RejoinChannel", "LeaveChannel", "Whois", "CloseChat", "UsersCountFormat", "NoUsersLoaded", "UsersOnlyForChannels",
    "StatusReadyToConnectDetail", "ConnectionSummaryWithIdentity", "LocalStateConnectionPreferencesSaveFailed", "SessionSummaryDisconnected",
    "SessionSummaryFormat", "InsecureTls", "Tls", "NetworkDisconnected", "StatusDisconnected", "StatusConnecting", "StatusConnected",
    "StatusReconnecting", "StatusDisconnectedByCore", "StatusConnectionError", "HostCannotBeEmpty", "PortRangeError",
    "DccAccept", "DccDecline", "DccOfferHint", "DccConnecting", "DccConnected", "DccDisconnected", "DccFailed", "DccSendFailed", "DccDisconnect", "DccInput",
    "UseSpaceSavingLayout", "Overview",
    .. themes.Select(AppThemeCatalog.GetThemeDisplayKey)
];

// What only this client says: English, then the languages someone has translated it to.
var extra = new (string Key, Dictionary<string, string> Texts)[]
{
    ("Notifications", new() { ["en"] = "Notifications", ["cs"] = "Oznámení", ["da"] = "Notifikationer", ["de"] = "Benachrichtigungen", ["el"] = "Ειδοποιήσεις", ["eo"] = "Sciigoj", ["es"] = "Notificaciones", ["et"] = "Teavitused", ["fi"] = "Ilmoitukset", ["fr"] = "Notifications", ["gl"] = "Notificacións", ["hi"] = "सूचनाएँ", ["hu"] = "Értesítések", ["it"] = "Notifiche", ["ja"] = "通知", ["ko"] = "알림", ["lt"] = "Pranešimai", ["mr"] = "सूचना", ["nb"] = "Varsler", ["nl"] = "Meldingen", ["oc"] = "Notificacions", ["pa"] = "ਸੂਚਨਾਵਾਂ", ["pl"] = "Powiadomienia", ["pt"] = "Notificações", ["pt_BR"] = "Notificações", ["ro"] = "Notificări", ["ru"] = "Уведомления", ["sl"] = "Obvestila", ["sq"] = "Njoftimet", ["sr"] = "Обавештења", ["sv"] = "Aviseringar", ["tr"] = "Bildirimler", ["uk"] = "Сповіщення", ["zh_CN"] = "通知" }),
    ("NotifyHint", new() { ["en"] = "Show mentions and private messages on the desktop", ["nb"] = "Vis omtaler og private meldinger på skrivebordet" }),
    ("DeleteHint", new() { ["en"] = "This also deletes its history on the core, for all your clients.", ["nb"] = "Dette sletter også historikken på kjernen, for alle klientene dine." }),
    ("Search", new() { ["en"] = "Search", ["cs"] = "Hledat", ["da"] = "Søg", ["de"] = "Suchen", ["el"] = "Αναζήτηση", ["eo"] = "Serĉi", ["es"] = "Buscar", ["et"] = "Otsi", ["fi"] = "Hae", ["fr"] = "Rechercher", ["gl"] = "Buscar", ["hi"] = "खोजें", ["hu"] = "Keresés", ["it"] = "Cerca", ["ja"] = "検索", ["ko"] = "검색", ["lt"] = "Ieškoti", ["mr"] = "शोधा", ["nb"] = "Søk", ["nl"] = "Zoeken", ["oc"] = "Cercar", ["pa"] = "ਖੋਜੋ", ["pl"] = "Szukaj", ["pt"] = "Procurar", ["pt_BR"] = "Pesquisar", ["ro"] = "Caută", ["ru"] = "Поиск", ["sl"] = "Iskanje", ["sq"] = "Kërko", ["sr"] = "Претрага", ["sv"] = "Sök", ["tr"] = "Ara", ["uk"] = "Пошук", ["zh_CN"] = "搜索" }),
    ("NoEmojiFound", new() { ["en"] = "No emoji found", ["nb"] = "Fant ingen emojier" }),
    ("Cancel", new() { ["en"] = "Cancel", ["nb"] = "Avbryt" }),
    ("EnterLogin", new() { ["en"] = "Enter your username and password", ["nb"] = "Skriv inn brukernavn og passord" }),
    ("KeyringUnusable", new() { ["en"] = "The keyring could not be used", ["nb"] = "Nøkkelringen kunne ikke brukes" }),
    ("NoSavedPassword", new() { ["en"] = "No saved password: {0}", ["nb"] = "Ikke noe lagret passord: {0}" }),
    ("PasswordNotSaved", new() { ["en"] = "The password was not saved: {0}", ["nb"] = "Passordet ble ikke lagret: {0}" }),
    ("PasswordNotRemoved", new() { ["en"] = "The saved password was not removed: {0}", ["nb"] = "Det lagrede passordet ble ikke fjernet: {0}" }),
    ("BrowserFailed", new() { ["en"] = "The browser could not be opened", ["nb"] = "Nettleseren kunne ikke åpnes" }),
    ("LinkLost", new() { ["en"] = "Lost the connection to the core", ["nb"] = "Mistet forbindelsen til kjernen" }),
    ("CoreSilent", new() { ["en"] = "The core stopped answering", ["nb"] = "Kjernen sluttet å svare" }),
};
string Extra(Dictionary<string, string> t, string code) => t.GetValueOrDefault(code) ?? t["en"];

o = new StringBuilder("/// Every text the window shows, by language. Written by tools/catalog from the C# app's\n/// UiTextCatalog; do not edit.\nnamespace quasselglow\n\n");
var at = 0;
foreach (var k in keys.Concat(extra.Select(e => e.Key))) o.Append($"pub const {Name(k)}: u64 = {at++}\n");
var languages = text.SupportedLanguages;
o.Append($"\npub const WORD_COUNT: u64 = {at}\npub const LANGUAGE_COUNT: u64 = {languages.Count}\npub const ENGLISH: u64 = {languages.ToList().FindIndex(l => l.Code == "en_US")}\n\n");
void Table(string doc, string name, Func<UiLanguageOption, string> value)
{
    o.Append($"/// {doc}\npub fn {name}(language: u64) -> str {{\n    match language {{\n");
    for (var i = 1; i <= languages.Count; i++) o.Append($"        {(i == languages.Count ? "_" : i.ToString())} => \"{value(languages[i % languages.Count])}\"\n");
    o.Append("    }\n}\n\n");
}
Table("The code a language is saved under.", "language_code", l => l.Code);
Table("What a language calls itself.", "language_name", l => Quote(l.DisplayName));
Table("The words of a language in the order above, one on each line.", "language_text", l =>
{
    text.SetLanguage(l.Code);
    if (text.CurrentLanguageCode != l.Code) throw new InvalidOperationException(l.Code);
    var words = keys.Select(text.Get).Concat(extra.Select(e => Extra(e.Texts, l.Code))).ToArray();
    if (words.Any(w => w.Contains('\n')) || keys.Where((k, i) => words[i] == k && text.Get(k) == k && k.Length > 12).Any()) throw new InvalidOperationException("missing text in " + l.Code);
    return string.Join("\\n", words.Select(Quote));
});
File.WriteAllText(Path.Combine(folder, "words.blood"), o.ToString().TrimEnd('\n') + "\n");
