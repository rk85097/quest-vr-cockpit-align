"""Build and sign the Quest QR reader with a private local development key."""
import os
import hashlib
from pathlib import Path
import secrets
import subprocess
import zipfile

root = Path(__file__).resolve().parent
tools = root / "tools"
build = root / "build"
out = root / "output"
classes = build / "android-classes"
for folder in (classes, out, root / "tmp"):
    folder.mkdir(parents=True, exist_ok=True)
jdk = Path(os.environ["JAVA_HOME"]) / "bin"
sdk = Path(os.environ["ANDROID_HOME"])
bt = sdk / "build-tools/34.0.0"
android = sdk / "platforms/android-34/android.jar"
zxing = tools / "zxing-core-3.5.3.jar"
if hashlib.sha256(zxing.read_bytes()).hexdigest() != "8d8064c1636fdaef7189dd9055c7d59950a8940a12f2293956446ec3c109fd82":
    raise SystemExit("Expected the official ZXing Core 3.5.3 JAR.")
env = dict(os.environ, TEMP=str(root / "tmp"), TMP=str(root / "tmp"))
vm = ["-XX:-UsePerfData", "-Djava.io.tmpdir=" + env["TMP"], "-Duser.home=" + str(build)]

def run(*args):
    subprocess.run(list(map(str, args)), check=True, env=env, cwd=root)

run(bt/"aapt2.exe", "link", "-I", android, "--manifest", root/"android/AndroidManifest.xml",
    "--min-sdk-version", "29", "--target-sdk-version", "34", "-o", build/"base.apk")
run(jdk/"javac.exe", *["-J" + v for v in vm], "-encoding", "UTF-8", "-source", "8", "-target", "8",
    "-bootclasspath", os.pathsep.join(map(str, [bt/"core-lambda-stubs.jar", android])),
    "-classpath", zxing, "-d", classes, *sorted((root/"android").glob("*.java")))
with zipfile.ZipFile(build/"reader.jar", "w") as jar:
    for c in classes.rglob("*.class"):
        jar.write(c, c.relative_to(classes).as_posix())
run(jdk/"java.exe", *vm, "-cp", bt/"lib/d8.jar", "com.android.tools.r8.D8", "--release", "--min-api", "29",
    "--lib", android, "--output", build/"reader-dex.zip", build/"reader.jar", zxing)
with zipfile.ZipFile(build/"base.apk") as base, zipfile.ZipFile(build/"reader-dex.zip") as dex, \
     zipfile.ZipFile(build/"unsigned.apk", "w") as result:
    for info in base.infolist():
        result.writestr(info, base.read(info))
    for wav in sorted((root/"android/voice").glob("*.wav")):
        result.write(wav, "assets/"+wav.name, compress_type=zipfile.ZIP_STORED)
    result.writestr("classes.dex", dex.read("classes.dex"), compress_type=zipfile.ZIP_DEFLATED)
run(bt/"zipalign.exe", "-f", "4", build/"unsigned.apk", build/"aligned.apk")
secret = build/"signing-password.local"
key = build/"test-signing.p12"
if secret.exists() != key.exists():
    raise SystemExit("Restore both the private signing key and its password before building.")
if not secret.exists():
    secret.write_text(secrets.token_hex(24), encoding="ascii")
env["QR_TEST_KEYPASS"] = secret.read_text(encoding="ascii")
if not key.exists():
    run(jdk/"keytool.exe", *["-J" + v for v in vm], "-genkeypair", "-keystore", key, "-storetype", "PKCS12",
        "-storepass:env", "QR_TEST_KEYPASS", "-alias", "qrtest", "-keyalg", "RSA", "-keysize", "2048",
        "-validity", "3650", "-dname", "CN=Cockpit QR Local Test")
apk = out/"Cockpit-QR-Test.apk"
signer = [jdk/"java.exe", *vm, "-jar", bt/"lib/apksigner.jar"]
run(*signer, "sign", "--ks", key, "--ks-pass", "env:QR_TEST_KEYPASS", "--v4-signing-enabled", "false",
    "--out", apk, build/"aligned.apk")
run(*signer, "verify", "--verbose", apk)
print(apk)
