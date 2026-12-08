/* Windows OpenSSL "applink" stub.
 *
 * When OpenSSL is used as DLLs (the vcpkg x64-windows triplet), the DLLs
 * call back into the executable through OPENSSL_Applink for CRT objects
 * (FILE *, sockets). Without it, any OpenSSL call that needs the uplink
 * fails at runtime with "OPENSSL_Uplink(...): no OPENSSL_Applink" — seen
 * in CI run #26 in the network and license tests, where the TLS server
 * loads its certificate/key from PEM files.
 *
 * Per OpenSSL's own guidance, <openssl/applink.c> must be included in
 * exactly one translation unit of the *executable* (not a static
 * library: the linker drops the unreferenced symbol from a library).
 * CMake adds this file to the application and test executables on
 * Windows only, when OpenSSL was found.
 */
#if defined(_WIN32)
#include <openssl/applink.c>
#endif
