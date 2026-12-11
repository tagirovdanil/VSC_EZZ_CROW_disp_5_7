"""Разовый скрипт: починить сохранённое состояние расширения ESP-IDF.

Расширение хранит снимок окружения в workspaceStorage (state.vscdb,
ключ espressif.esp-idf-extension) и НЕ пересчитывает его само.
В снимке отсутствовал IDF_PYTHON_ENV_PATH, поэтому путь к Python
получался пустым -> "Required dependency Python is missing.".

Скрипт берёт окружение у tools/idf553_activate.ps1 и записывает его
в CURRENT_IDF_CONFIGURATION / CURRENT_IDF_SETUP_ENV.
"""

import json
import os
import sqlite3
import subprocess
import sys

DB = r"C:\Users\danik\AppData\Roaming\Code\User\workspaceStorage\c5e3266b814125cd660c1b4fbf48006d\state.vscdb"
KEY = "espressif.esp-idf-extension"
ACTIVATE = r"C:\esp\projects\VSC_EZZ_CROW_disp_5_7\tools\idf553_activate.ps1"
POWERSHELL = r"C:\Windows\System32\WindowsPowerShell\v1.0\powershell.exe"

if not os.path.exists(DB):
    sys.exit("state.vscdb не найден: " + DB)

out = subprocess.run(
    [POWERSHELL, "-ExecutionPolicy", "Bypass", "-NoProfile", "-File", ACTIVATE, "-e"],
    capture_output=True, text=True, timeout=300,
).stdout

env = {}
for line in out.splitlines():
    line = line.strip()
    if "=" not in line:
        continue
    name, value = line.split("=", 1)
    env[name.strip()] = value.strip()

for need in ("IDF_PATH", "IDF_TOOLS_PATH", "IDF_PYTHON_ENV_PATH", "PATH"):
    if need not in env:
        sys.exit("в окружении нет %s, выход" % need)

python = os.path.join(env["IDF_PYTHON_ENV_PATH"], "Scripts", "python.exe")
if not os.path.exists(python):
    sys.exit("python не найден: " + python)

env["PYTHON"] = python

con = sqlite3.connect(DB, timeout=10)
row = con.execute("select value from ItemTable where key = ?", (KEY,)).fetchone()
if row is None:
    sys.exit("ключ %s не найден в state.vscdb" % KEY)

state = json.loads(row[0])
cfg = state.get("CURRENT_IDF_CONFIGURATION") or {}
cfg.update(env)
state["CURRENT_IDF_CONFIGURATION"] = cfg
state["CURRENT_IDF_SETUP_ENV"] = dict(env)

con.execute("update ItemTable set value = ? where key = ?", (json.dumps(state), KEY))
con.commit()
con.close()

print("OK")
print("IDF_PATH               =", env["IDF_PATH"])
print("IDF_TOOLS_PATH         =", env["IDF_TOOLS_PATH"])
print("IDF_PYTHON_ENV_PATH    =", env["IDF_PYTHON_ENV_PATH"])
print("PYTHON                 =", python)
