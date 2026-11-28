/*
 * Shim minimal pour l'en-tête OpenSSL <openssl/sha.h>.
 *
 * Seul SHA256() est utilisé par le projet (src/ssh/SshTransport.cpp).
 * Les en-têtes complets de MSYS2 ne peuvent pas être utilisés tels quels avec
 * MSVC : ils remplacent des en-têtes de la CRT (corecrt.h, winnt.h, ...).
 * Cette déclaration correspond à l'ABI d'OpenSSL 1.1/3.x sur x64.
 * Remplacer ce fichier par les en-têtes OpenSSL d'un paquet MSVC (vcpkg, ...)
 * si vous compilez contre une version différente.
 */
#ifndef OPENSSL_SHA_H
#define OPENSSL_SHA_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SHA256_DIGEST_LENGTH 32

unsigned char *SHA256(const unsigned char *d, size_t n, unsigned char *md);

#ifdef __cplusplus
}
#endif

#endif /* OPENSSL_SHA_H */
