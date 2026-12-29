# Aparelhos falsos contra uma instância isolada do LinuxLink (não toca nos pareamentos reais).
# Uso: dbus-run-session --config-file=tests/bus.conf -- python3 -I tests/server_test.py "$(mktemp -d)" "$PWD/desktop/build/linuxlink"
# Requer python-websockets. Leva cerca de 1 minuto.
import asyncio, base64, zlib, json, os, ssl, struct, subprocess, sys, time, urllib.parse, websockets

S = sys.argv[1]
ctx = ssl.create_default_context(); ctx.check_hostname = False; ctx.verify_mode = ssl.CERT_NONE

def ok(cond, what):
    print(("OK    " if cond else "FALHOU ") + what, flush=True)

async def connect(port, **hello):
    ws = await websockets.connect(f"wss://127.0.0.1:{port}", ssl=ctx, max_size=None, ping_interval=None)
    await ws.send(json.dumps({"type": "hello", **hello}))
    return ws, json.loads(await ws.recv())

async def main():
    env = dict(os.environ, XDG_CONFIG_HOME=f"{S}/cfg", XDG_CACHE_HOME=f"{S}/home/cache", TMPDIR=f"{S}/tmp", HOME=f"{S}/home",
               QT_QPA_PLATFORM="offscreen", QT_FORCE_STDERR_LOGGING="1", PATH="/usr/bin")
    os.makedirs(f"{S}/tmp", exist_ok=True); os.makedirs(f"{S}/home", exist_ok=True)
    env["PATH"] = "/usr/bin"
    app = subprocess.Popen([sys.argv[2], "--print-pairing"], env=env, stdout=subprocess.PIPE,
                           stderr=open(f"{S}/app.log", "w"), text=True)
    try:
        uri = app.stdout.readline().strip()
        q = urllib.parse.parse_qs(uri.split("?", 1)[1])
        port = int(q["p"][0])
        a, r = await connect(port, id="dev-a", name="Celular A", model="A", token=q["t"][0])
        ok(r["type"] == "paired", "pareamento")
        sa = r["secret"]
        b, r = await connect(port, id="dev-b", name="Tablet B", model="B", token=q["t"][0])
        ok(r["type"] == "error", "token usado nao serve para outro aparelho")
        # imagem do cartão: guarda a que for imagem de verdade, ignora o resto, apaga quando vem vazia
        def chunk(kind, data): return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
        png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 2, 2, 8, 2, 0, 0, 0)) \
            + chunk(b"IDAT", zlib.compress(b"\0" + b"\x80" * 6 + b"\0" + b"\x40" * 6)) + chunk(b"IEND", b"")
        async def picture(data):
            await a.send(json.dumps({"type": "wallpaper", "image": base64.b64encode(data).decode()}))
            await a.send(json.dumps({"type": "ping"})); await a.recv()
            d = f"{S}/cfg/linuxlink/wallpapers"
            return sorted(os.listdir(d)) if os.path.isdir(d) else []
        files = await picture(png)
        ok(len(files) == 2, "imagem do cartao guardada")
        ok(await picture(b"nao sou imagem") == files, "dado que nao e imagem e ignorado")
        ok(await picture(b"") == [], "imagem retirada apaga os arquivos")
        # arquivo recebido do aparelho
        payload = os.urandom(600_000)
        await a.send(json.dumps({"type": "file_start", "tid": 1, "name": "foto.bin", "purpose": "file", "size": len(payload)}))
        for i in range(0, len(payload), 256 * 1024):
            await a.send(struct.pack(">i", 1) + payload[i:i + 256 * 1024])
        await a.send(json.dumps({"type": "file_end", "tid": 1}))
        await a.send(json.dumps({"type": "ping"}))
        ok(json.loads(await a.recv())["type"] == "pong", "ping/pong")
        dest = None
        for root, _, files in os.walk(f"{S}/home"):
            if "foto.bin" in files: dest = os.path.join(root, "foto.bin")
        ok(dest and open(dest, "rb").read() == payload, "arquivo recebido integro")
        # "so copiar": fica no cache, fora da pasta de downloads
        await a.send(json.dumps({"type": "file_start", "tid": 3, "name": "copia.bin", "purpose": "copy", "batch": 1, "size": 1000}))
        await a.send(struct.pack(">i", 3) + b"y" * 1000)
        await a.send(json.dumps({"type": "file_end", "tid": 3}))
        await a.send(json.dumps({"type": "ping"})); await a.recv()
        found = [os.path.join(r, f) for r, _, fs in os.walk(f"{S}/home") for f in fs if f == "copia.bin"]
        ok(len(found) == 1 and "/copied/1/" in found[0], "so copiar nao salva nos downloads")
        # arquivo pela metade + reconexao: o .part tem que sumir
        await a.send(json.dumps({"type": "file_start", "tid": 2, "name": "meio.bin", "purpose": "file", "size": 1000000}))
        await a.send(struct.pack(">i", 2) + b"x" * 1000)
        await a.send(json.dumps({"type": "ping"})); await a.recv()
        a2, r = await connect(port, id="dev-a", name="Celular A", model="A", secret=sa)
        ok(r["type"] == "welcome", "reconexao com segredo")
        await asyncio.sleep(1)
        left = [f for _, _, fs in os.walk(f"{S}/home") for f in fs if f.endswith(".part")]
        ok(not left, "conexao substituida descarta o arquivo pela metade")
        await a2.send(json.dumps({"type": "call", "state": "offhook", "number": "123", "name": ""}))
        await a2.send(json.dumps({"type": "cast_start", "width": 720, "height": 1600, "control": True}))
        await a2.send(json.dumps({"type": "ping"})); await a2.recv()
        await a2.close()
        await asyncio.sleep(1)
        # aparelho que some sem fechar: o PC tem que derrubar
        a3, r = await connect(port, id="dev-a", name="Celular A", model="A", secret=sa)
        a3.transport.pause_reading()
        t = time.time()
        while time.time() - t < 70:
            await asyncio.sleep(2)
            if "sem resposta" in open(f"{S}/app.log").read(): break
        ok("sem resposta" in open(f"{S}/app.log").read(), f"conexao muda derrubada em {time.time()-t:.0f}s")
        ok(app.poll() is None, "app continua vivo")
    finally:
        app.terminate(); app.wait(5)

asyncio.run(main())
