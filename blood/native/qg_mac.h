// What macOS does its own way; see qg_mac.m.
#ifndef QG_MAC_H
#define QG_MAC_H
#include <stddef.h>
#include <stdint.h>
enum { FIND = 1, KEEP = 2, FORGET = 3 };
/// Whether the system trusts these certificates, the server's own first, for `host`.
int qg_mac_trusted(const uint8_t *const *der, const size_t *len, size_t count, const char *host);
void qg_mac_note(const char *title, const char *body);
/// Finds, keeps or forgets a password. `text` is the password, or after a failure the reason.
int qg_mac_keyring(uint32_t op, const char *account, char *text, size_t cap);
#endif
