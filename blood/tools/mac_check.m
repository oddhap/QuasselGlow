// Checks native/qg_mac.m on a Mac: mac_check HOST CERTIFICATE.der..., with the chain HOST sends.
#import <Foundation/Foundation.h>
#include "../native/qg_mac.h"
uint64_t qg_desk_language(uint8_t *out, size_t cap);
uint32_t qg_emoji_paint(const uint8_t *text, uint64_t len, uint8_t *out, uint64_t cap, uint32_t side);
static int bad;
static void is(int ok, const char *what) { printf("%s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) bad = 1; }
static uint8_t px[64 * 64 * 4];
static int paint(const char *s) {
    int seen = 0;
    if (!qg_emoji_paint((const uint8_t *)s, strlen(s), px, sizeof px, 64)) return 0;
    for (size_t i = 0; i < sizeof px; i += 4) if (px[i + 3] > 200 && px[i] != px[i + 2]) seen++;
    return seen;
}
int main(int argc, char **argv) {
    const char *who = "mac_check@example.org:1";
    char text[1024];
    strcpy(text, "førsté"); is(qg_mac_keyring(KEEP, who, text, sizeof text), "keeps a password");
    is(text[0] == 0, "wipes it afterwards");
    is(qg_mac_keyring(FIND, who, text, sizeof text) && !strcmp(text, "førsté"), "finds it");
    strcpy(text, "andre"); is(qg_mac_keyring(KEEP, who, text, sizeof text), "keeps another in its place");
    is(qg_mac_keyring(FIND, who, text, sizeof text) && !strcmp(text, "andre"), "finds that one");
    is(qg_mac_keyring(FORGET, who, text, sizeof text), "forgets it");
    is(!qg_mac_keyring(FIND, who, text, sizeof text), "no longer finds it");
    printf("      %s\n", text);
    const uint8_t *der[8]; size_t len[8], n = 0;
    NSMutableArray *files = [NSMutableArray array];
    for (int i = 2; i < argc && n < 8; i++) {
        NSData *d = [NSData dataWithContentsOfFile:@(argv[i])];
        if (d) { [files addObject:d]; der[n] = d.bytes; len[n++] = d.length; }
    }
    is(n > 1 && qg_mac_trusted(der, len, n, argv[1]), "trusts a public certificate");
    is(n > 1 && !qg_mac_trusted(der, len, n, "wrong.example.org"), "not for another host");
    is(n > 1 && !qg_mac_trusted(der + 1, len + 1, n - 1, argv[1]), "not the issuer's in its place");
    is(paint("😀") > 500 && paint("👨‍👩‍👧") > 200 && paint("🇳🇴") > 200 && paint("👍🏽") > 200, "paints emoji");
    is(!paint("a") && !paint("ab"), "paints no letters");
    uint64_t k = qg_desk_language((uint8_t *)text, 64);
    is(k > 1, "knows the language"); printf("      %.*s\n", (int)k, text);
    return bad;
}
