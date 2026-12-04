# Signing Phosphor for macOS

Phosphor saves passwords in the macOS Keychain. The Keychain remembers which
app may read them by the app's code signature, and asks before any other
app, or a differently signed version of Phosphor, reads them.

An ad-hoc signature changes with every build, so with one, every update
would look like a new app and the Keychain would ask again. Phosphor is
therefore signed with its own certificate, "Phosphor Code Signing". Every
build signed with it has the same designated requirement:

    identifier "app.phosphor.Phosphor" and certificate root = H"<certificate SHA-1>"

so a password allowed once stays allowed across updates.

The certificate is self-signed. It is not an Apple Developer ID: macOS still
shows its first-open warning for downloaded copies (right-click, Open), and
the app isn't notarized. A Developer ID would replace it; that changes the
signature once, and the Keychain asks once more.

## Where it lives

- **Release builds** (GitHub Actions): the repository secrets
  `MACOS_SIGNING_P12` (the .p12 file, base64) and `MACOS_SIGNING_PASSWORD`.
  The workflow imports them into a temporary keychain. Without the secrets
  (in a fork, say) the app is signed ad hoc.
- **Your Mac**: the maintainer's login Keychain, for development builds.
  CMake signs `Phosphor.app` after each build when the identity is there
  (override with `-DPHOSPHOR_CODESIGN_IDENTITY=...`, or set it empty for
  ad hoc), and `scripts/package-macos.sh` uses it too.

Keep a backup of the .p12 and its password somewhere safe. If the
certificate is lost, a new one changes the signature, and every user is
asked once more for each saved password.

## Making a new certificate

    openssl req -x509 -newkey rsa:3072 -nodes -days 3650 \
      -subj "/CN=Phosphor Code Signing/O=Phosphor" \
      -addext "basicConstraints=critical,CA:false" \
      -addext "keyUsage=critical,digitalSignature" \
      -addext "extendedKeyUsage=critical,codeSigning" \
      -keyout key.pem -out cert.pem
    openssl pkcs12 -export -legacy -inkey key.pem -in cert.pem \
      -name "Phosphor Code Signing" -out phosphor-signing.p12
    security import phosphor-signing.p12 -k ~/Library/Keychains/login.keychain-db -T /usr/bin/codesign
    base64 -i phosphor-signing.p12 | gh secret set MACOS_SIGNING_P12
    gh secret set MACOS_SIGNING_PASSWORD
