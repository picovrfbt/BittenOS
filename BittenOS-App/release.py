"""Publish the built apps as a GitHub release the apps' updaters will find.

Run after building both (gradlew assembleMaskDebug assembleLinkDebug) and pushing: python release.py
Tags app-<code> from version.json and attaches both APKs:
  BittenOS.apk       the full app, for the mask's own phone
  BittenOS-Link.apk  BittenOS Link, for the personal phone
Each app's updater takes the file with its own name. BittenOS.apk goes up first, because app
versions before the split take the first APK they find.
"""
import json, os, shutil, subprocess, sys

here = os.path.dirname(os.path.abspath(__file__))
v = json.load(open(os.path.join(here, "version.json"), encoding="utf-8"))
built = os.path.join(here, "app", "build", "outputs", "apk")
files = []
for flavor, name in (("mask", "BittenOS.apk"), ("link", "BittenOS-Link.apk")):
    out = os.path.join(here, name)
    shutil.copyfile(os.path.join(built, flavor, "debug", f"app-{flavor}-debug.apk"), out)
    files.append(out)
tag = f"app-{v['code']}"
branch = subprocess.check_output(["git", "rev-parse", "--abbrev-ref", "HEAD"], cwd=here, text=True).strip()
sys.exit(subprocess.call(["gh", "release", "create", tag, *files, "--repo", "picovrfbt/BittenOS", "--target", branch,
                          "--title", f"BittenOS app v{v['name']}", "--notes", v.get("notes", "")]))
