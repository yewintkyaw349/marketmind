#include <stdio.h>
#include <string.h>
#include <sodium.h>

int main(void)
{
    if (sodium_init() < 0) {
        fprintf(stderr, "Libsodium initialization failed.\n");
        return 1;
    }

    const char password[] = "MarketMind-Test-Password-123!";
    char password_hash[crypto_pwhash_STRBYTES];

    if (crypto_pwhash_str(
            password_hash,
            password,
            strlen(password),
            crypto_pwhash_OPSLIMIT_INTERACTIVE,
            crypto_pwhash_MEMLIMIT_INTERACTIVE
        ) != 0) {
        fprintf(stderr, "Password hashing failed.\n");
        return 1;
    }

    if (crypto_pwhash_str_verify(
            password_hash,
            password,
            strlen(password)
        ) != 0) {
        fprintf(stderr, "Password verification failed.\n");
        return 1;
    }

    puts("[SUCCESS] Libsodium initialized.");
    puts("[SUCCESS] Argon2id password hashing works.");
    puts("[SUCCESS] Password verification works.");

    return 0;
}