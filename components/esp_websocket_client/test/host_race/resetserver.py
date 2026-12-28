# TLS websocket server. Mode 'reset' (default, port 8443): streams frames and resets the connection at a random moment.
# Mode 'silent' (port 8444): after the handshake it neither reads nor writes nor closes, so the client's writes time out.
import asyncio, base64, hashlib, random, socket, ssl, struct, sys
SILENT = len(sys.argv) > 1 and sys.argv[1] == 'silent'
ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); ctx.load_cert_chain('cert.pem', 'key.pem')
async def handle(r, w):
    req = await r.readuntil(b'\r\n\r\n')
    key = [l.split(b':', 1)[1].strip() for l in req.split(b'\r\n') if l.lower().startswith(b'sec-websocket-key')][0]
    acc = base64.b64encode(hashlib.sha1(key + b'258EAFA5-E914-47DA-95CA-C5AB0DC85B11').digest())
    w.write(b'HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ' + acc + b'\r\n\r\n')
    if SILENT:
        await asyncio.sleep(3600); return
    async def drain():
        while await r.read(65536): pass
    d = asyncio.create_task(drain())
    end = asyncio.get_running_loop().time() + random.uniform(0.02, 0.3)
    p = b"x" * 8000
    while asyncio.get_running_loop().time() < end:
        w.write(b"\x81" + bytes([126]) + struct.pack(">H", len(p)) + p); await w.drain()
    sock = w.get_extra_info('socket'); sock.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack('ii', 1, 0))
    w.transport.abort(); d.cancel()
async def main():
    s = await asyncio.start_server(lambda r, w: asyncio.create_task(safe(r, w)), '127.0.0.1', 8444 if SILENT else 8443, ssl=ctx)
    async with s: await s.serve_forever()
async def safe(r, w):
    try: await handle(r, w)
    except Exception: w.transport.abort()
asyncio.run(main())
