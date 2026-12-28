# TLS websocket server for DEV-5075/DEV-5071 (port 8445): sends a PING every PING_MS while strictly parsing every frame the
# client sends. Counts TLS record errors and WebSocket framing errors; prints one summary line per connection.
import asyncio, base64, hashlib, os, ssl, struct, sys
PING_MS = float(os.environ.get('PING_MS', '1')); CONN_S = float(os.environ.get('CONN_S', '2'))
ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); ctx.load_cert_chain('cert.pem', 'key.pem')
n = 0
async def frames(r, st):
    while True:
        b0, b1 = await r.readexactly(2)
        op, masked, ln = b0 & 0x0f, b1 & 0x80, b1 & 0x7f
        if ln == 126: ln = struct.unpack('>H', await r.readexactly(2))[0]
        elif ln == 127: ln = struct.unpack('>Q', await r.readexactly(8))[0]
        if not masked: raise ValueError('unmasked frame op=%d' % op)
        if op not in (1, 8, 9, 10) or not b0 & 0x80: raise ValueError('bad opcode/fin b0=0x%02x' % b0)
        if ln > 4096: raise ValueError('implausible length %d op=%d' % (ln, op))
        m = await r.readexactly(4); p = bytes(c ^ m[i % 4] for i, c in enumerate(await r.readexactly(ln)))
        if op == 1 and p != b'x' * 700: raise ValueError('corrupt text payload len=%d' % ln)
        if op == 10 and (ln != 4 or not p.startswith(b'p')): raise ValueError('corrupt pong payload %r' % p[:8])
        st[op] = st.get(op, 0) + 1
async def handle(r, w):
    global n; n += 1; me = n; st = {}; err = 'none'
    try:
        req = await r.readuntil(b'\r\n\r\n')
        key = [l.split(b':', 1)[1].strip() for l in req.split(b'\r\n') if l.lower().startswith(b'sec-websocket-key')][0]
        acc = base64.b64encode(hashlib.sha1(key + b'258EAFA5-E914-47DA-95CA-C5AB0DC85B11').digest())
        w.write(b'HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ' + acc + b'\r\n\r\n')
        async def pinger():
            i = 0
            while True:
                i += 1; w.write(b'\x89\x04' + b'p' + struct.pack('>I', i)[1:]); await w.drain(); await asyncio.sleep(PING_MS / 1000)
        pt = asyncio.create_task(pinger())
        try: await asyncio.wait_for(frames(r, st), CONN_S)
        except asyncio.TimeoutError: pass
        finally: pt.cancel()
    except ssl.SSLError as e: err = 'TLS ' + (e.reason or str(e))
    except ValueError as e: err = 'FRAME ' + str(e)
    except (asyncio.IncompleteReadError, ConnectionError) as e: err = 'conn ' + type(e).__name__
    print('conn %d err=%s text=%d pong=%d' % (me, err, st.get(1, 0), st.get(10, 0)), flush=True)
    w.transport.abort()
async def main():
    s = await asyncio.start_server(handle, '127.0.0.1', 8445, ssl=ctx)
    async with s: await s.serve_forever()
asyncio.run(main())
