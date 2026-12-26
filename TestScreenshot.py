from pathlib import Path

source = Path(__file__).with_name("Monitor.cpp").read_text(encoding="utf-8")
shot = source[source.index("void requestScreenshot("):source.index("JsonObject subObject(")]
assert "confirmShot" not in source
assert "--confirm-shot" not in source
assert 'api.post(L"sendPhoto"' in shot
assert "ReadConsole" not in shot and "CreateProcess" not in shot
assert 'if (!event.HasKey(L"from") || !allowed(event, msg, owner)) continue;' in source
print("PASS: no screenshot console prompt; owner check retained")
