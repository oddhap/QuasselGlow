// macOS's own services: the Keychain, notifications, whom to trust, the user's language, and
// colour emoji. Everything here may be called from any thread.
#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>
#import <Security/Security.h>
#import <UserNotifications/UserNotifications.h>
#include "qg_mac.h"

int qg_mac_trusted(const uint8_t *const *der, const size_t *len, size_t count, const char *host) {
    @autoreleasepool {
        NSMutableArray *chain = [NSMutableArray array];
        for (size_t i = 0; i < count; i++) {
            NSData *data = [NSData dataWithBytes:der[i] length:len[i]];
            id one = CFBridgingRelease(SecCertificateCreateWithData(NULL, (__bridge CFDataRef)data));
            if (one) [chain addObject:one];
            else if (i == 0) return 0;
        }
        NSString *name = [NSString stringWithUTF8String:host];
        if (!chain.count || !name) return 0;
        id policy = CFBridgingRelease(SecPolicyCreateSSL(true, (__bridge CFStringRef)name));
        SecTrustRef trust = NULL;
        if (SecTrustCreateWithCertificates((__bridge CFArrayRef)chain, (__bridge CFTypeRef)policy, &trust) != errSecSuccess || !trust) return 0;
        bool ok = SecTrustEvaluateWithError(trust, NULL);
        CFRelease(trust);
        return ok;
    }
}

void qg_mac_note(const char *title, const char *body) {
    @autoreleasepool {
        // The notification centre stops a program that is not in an app bundle.
        if (![NSBundle mainBundle].bundleIdentifier) return;
        UNMutableNotificationContent *content = [UNMutableNotificationContent new];
        content.title = [NSString stringWithUTF8String:title] ?: @"";
        content.body = [NSString stringWithUTF8String:body] ?: @"";
        // The same name each time, so a new one takes the place of the last.
        UNNotificationRequest *request = [UNNotificationRequest requestWithIdentifier:@"message" content:content trigger:nil];
        UNUserNotificationCenter *center = [UNUserNotificationCenter currentNotificationCenter];
        // Asks the user the first time only.
        [center requestAuthorizationWithOptions:UNAuthorizationOptionAlert completionHandler:^(BOOL granted, NSError *error) {
            (void)error;
            if (granted) [center addNotificationRequest:request withCompletionHandler:nil];
        }];
    }
}

int qg_mac_keyring(uint32_t op, const char *account, char *text, size_t cap) {
    @autoreleasepool {
        NSDictionary *login = @{
            (__bridge id)kSecClass: (__bridge id)kSecClassGenericPassword,
            (__bridge id)kSecAttrService: @"QuasselGlow",
            (__bridge id)kSecAttrAccount: [NSString stringWithUTF8String:account] ?: @"",
        };
        OSStatus status;
        if (op == KEEP) {
            NSData *secret = [NSData dataWithBytes:text length:strlen(text)];
            memset_s(text, cap, 0, cap);
            NSDictionary *change = @{(__bridge id)kSecValueData: secret};
            status = SecItemUpdate((__bridge CFDictionaryRef)login, (__bridge CFDictionaryRef)change);
            if (status == errSecItemNotFound) {
                NSMutableDictionary *item = [login mutableCopy];
                [item addEntriesFromDictionary:change];
                item[(__bridge id)kSecAttrLabel] = [NSString stringWithFormat:@"QuasselGlow: %s", account];
                status = SecItemAdd((__bridge CFDictionaryRef)item, NULL);
            }
        } else if (op == FORGET) {
            status = SecItemDelete((__bridge CFDictionaryRef)login);
            if (status == errSecItemNotFound) status = errSecSuccess;
        } else {
            NSMutableDictionary *query = [login mutableCopy];
            query[(__bridge id)kSecReturnData] = @YES;
            CFTypeRef found = NULL;
            status = SecItemCopyMatching((__bridge CFDictionaryRef)query, &found);
            NSData *secret = CFBridgingRelease(found);
            if (status == errSecSuccess) {
                if (secret.length < cap) {
                    memcpy(text, secret.bytes, secret.length);
                    text[secret.length] = 0;
                } else status = errSecItemNotFound;
            }
        }
        if (status == errSecSuccess) return 1;
        NSString *why = status == errSecItemNotFound ? @"no password is stored for this login" : CFBridgingRelease(SecCopyErrorMessageString(status, NULL));
        snprintf(text, cap, "%s", why ? why.UTF8String : "the Keychain could not be used");
        return 0;
    }
}

/// The user's first language, as `nb-NO`: an app started from the Finder has no LANG.
uint64_t qg_desk_language(uint8_t *out, size_t cap) {
    @autoreleasepool {
        const char *code = [NSLocale preferredLanguages].firstObject.UTF8String;
        size_t n = code ? strlen(code) : 0;
        if (n > cap) return 0;
        if (n) memcpy(out, code, n);
        return n;
    }
}

/// Paints the emoji `text` as side x side straight-alpha RGBA. 0 when the font has no picture of it.
uint32_t qg_emoji_paint(const uint8_t *text, uint64_t len, uint8_t *out, uint64_t cap, uint32_t side) {
    if (!side || side > 512 || cap < (uint64_t)side * side * 4 || !len || len > 256) return 0;
    @autoreleasepool {
        NSString *s = [[NSString alloc] initWithBytes:text length:(NSUInteger)len encoding:NSUTF8StringEncoding];
        if (!s) return 0;
        const CGFloat size = side;
        id font = CFBridgingRelease(CTFontCreateWithName(CFSTR("AppleColorEmoji"), size, NULL));
        NSAttributedString *styled = [[NSAttributedString alloc] initWithString:s attributes:@{(__bridge id)kCTFontAttributeName: font}];
        id line = CFBridgingRelease(CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)styled));
        for (id run in (__bridge NSArray *)CTLineGetGlyphRuns((__bridge CTLineRef)line)) {
            // Another font was found for it, or none.
            NSDictionary *used = (__bridge NSDictionary *)CTRunGetAttributes((__bridge CTRunRef)run);
            NSString *name = CFBridgingRelease(CTFontCopyPostScriptName((__bridge CTFontRef)used[(__bridge id)kCTFontAttributeName]));
            CGGlyph glyph = 0;
            if (CTRunGetGlyphCount((__bridge CTRunRef)run) > 0) CTRunGetGlyphs((__bridge CTRunRef)run, CFRangeMake(0, 1), &glyph);
            if (!glyph || ![name containsString:@"AppleColorEmoji"]) return 0;
        }
        memset(out, 0, (size_t)side * side * 4);
        CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        CGContextRef c = CGBitmapContextCreate(out, side, side, 8, (size_t)side * 4, space, (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
        CGColorSpaceRelease(space);
        if (!c) return 0;
        CGRect box = CTLineGetImageBounds((__bridge CTLineRef)line, c);
        CGFloat large = MAX(box.size.width, box.size.height);
        if (large > 0) {
            CGFloat scale = side / large;
            CGContextTranslateCTM(c, side / 2.0, side / 2.0);
            CGContextScaleCTM(c, scale, scale);
            CGContextSetTextMatrix(c, CGAffineTransformIdentity);
            CGContextSetTextPosition(c, -CGRectGetMidX(box), -CGRectGetMidY(box));
            CTLineDraw((__bridge CTLineRef)line, c);
        }
        CGContextRelease(c);
        if (!(large > 0)) return 0;
        for (size_t i = 0; i < (size_t)side * side * 4; i += 4) {
            unsigned a = out[i + 3];
            if (a && a < 255) for (int k = 0; k < 3; k++) { unsigned v = (out[i + k] * 255u + a / 2) / a; out[i + k] = (uint8_t)(v > 255 ? 255 : v); }
        }
        return 1;
    }
}
