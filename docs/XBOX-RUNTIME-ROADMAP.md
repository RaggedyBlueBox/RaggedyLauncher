# Xbox in-process runtime work

The existing UWP host produces a launcher shell, not a playable game. The current loopback process runner is an experimental integration point and does not provide a JVM. It must not be interpreted as an Xbox Java runtime.

## Target architecture

Keep the game in the UWP process and develop the launcher, runtime integration, and window/input adaptation independently. A packaged JVM needs to be compatible with the Xbox UWP sandbox; merely packaging an ordinary desktop JRE is not evidence of compatibility. The native host must create a JVM through the JNI invocation interface, set the class path and required Java options, invoke the game entry point, and handle the one-VM-per-process lifecycle. Avoid displaying or persisting account access tokens and account identifiers.

A real rendering implementation must provide the desktop graphics behavior required by the chosen Minecraft, loader, and modpack versions, and present to a UWP Direct3D surface. Microsoft's ANGLE documentation describes translating **OpenGL ES** to Direct3D 11; it does not by itself establish support for Minecraft's desktop OpenGL requirements. Any Mesa-based or other solution requires an independently obtained, license-reviewed UWP-compatible build and device testing. Vulkan requires its own evaluated backend; it is not implied by OpenGL translation.

## Work remaining before calling a build playable

1. Select and document a redistributable UWP-compatible JVM, its source, license, build configuration, supported Java versions, and provenance. Build and test its startup in the Xbox UWP process.
2. Implement the JNI host against the official JNI specification and provide a controller-accessible lifecycle without blocking the UWP UI thread. Test a minimal Java program on Series S before attempting Minecraft.
3. Implement and test the graphics, window, input, and native library adaptations required for the game and loader. Verify capabilities on the actual device.
4. Obtain and validate official Minecraft metadata and files, loader metadata, and actual Simply Legacy and Re-Console releases. Construct version-specific launch plans and asset installation with integrity verification and per-profile isolation. Catalog labels alone are not compatibility evidence.
5. Configure an approved public Microsoft application ID and verify the genuine sign-in, entitlement, profile, and token flow. Never bypass ownership checks or log credentials.
6. Run the actual modpacks on the console, verify world creation, controller input, rendering, shutdown, and second-launch behavior, then produce a signed package.

## Primary references

- JNI Invocation API: https://docs.oracle.com/en/java/javase/25/docs/specs/jni/invocation.html
- Packaged library loading: https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-loadpackagedlibrary
- UWP graphics guidance: https://learn.microsoft.com/en-us/windows/uwp/gaming/port-from-opengl-es-2-0-to-directx-11-1
- Xbox UWP limitations: https://learn.microsoft.com/en-us/uwp/extension-sdks/uwp-limitations-on-xbox

These are engineering requirements and references, not a claim that a runtime, renderer, or game is already implemented.

## Windows and Linux desktop targets

Windows and Linux must retain the same two modpack choices, verified account/ownership flow, profile isolation, and controller-first interface. Linux needs a native desktop host and process/graphics integration, with an AppImage built from the actual launcher and its documented redistributable dependencies. CI should verify that the AppImage starts on a clean Linux environment. A packaged placeholder is not a playable release.
