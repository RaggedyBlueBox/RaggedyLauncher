# Dependencies

This project has no vendored third-party runtime dependencies in the portable core.

## Current build dependencies

- C++20 compiler.
- CMake, optional.
- Pillow, development-time only, used to generate original PNG app assets.
- QR codes use the separately licensed upstream library listed below.

## Vendored archive dependency

- **miniz 3.1.2**, from https://github.com/richgel999/miniz/releases/tag/3.1.2, MIT license. Its original license is retained in `third_party/miniz/LICENSE`. Used to read Modrinth `.mrpack` ZIP archives. This dependency comes directly from its upstream project, independently of other launchers.

## JNI development headers

- **OpenJDK 25 JNI headers**, upstream commit `37d0de491651db00b2e5fe90918db7047ee97c8e` from https://github.com/openjdk/jdk25u, GPL-2.0-only with the Classpath Exception. The original notices and license are retained in `third_party/openjdk-jni`. These headers describe the standard JNI ABI; they are not a packaged JVM and do not establish Xbox compatibility.

## Linux cryptography

- **OpenSSL libcrypto**, discovered from the build environment, Apache-2.0 for OpenSSL 3.x. Used for SHA-256 and SHA-512 verification; distribution packages must supply its license and a compatible library. No OpenSSL source is vendored here.

## QR encoding

- **QR Code generator library**, Project Nayuki, upstream commit `9a217d443937f60cc56c1458c39a211d7f2d3af5`, MIT license, from https://github.com/nayuki/QR-Code-generator. Its original license notice is retained in both vendored source files in `third_party/qrcodegen`. Used to encode Microsoft’s verification URL and, for its link endpoint, the supplied short user code. The OAuth device code and tokens are never included.

## Planned third-party components

These components are not yet vendored. Each needs a license review before inclusion.

- Java runtime.
- Minecraft official files, downloaded only after entitlement succeeds.
- Fabric, Forge, and NeoForge launch components.
- LWJGL.
- OpenGL or Vulkan compatibility layer.
- DirectX translation layer.
- HTTP and TLS provider.
- JSON library.
- Mod source clients.

No dependency may be copied from unrelated launcher source trees. Each dependency must be recorded with its source, version, license, and why it is needed.
