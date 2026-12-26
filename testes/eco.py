import socket,threading,hashlib,base64,struct,sys
def ler(c,n):
    b=b''
    while len(b)<n:
        x=c.recv(n-len(b))
        if not x: raise EOFError
        b+=x
    return b
def cli(c):
    try:
        h=b''
        while b'\r\n\r\n' not in h:
            x=c.recv(4096)
            if not x: return
            h+=x
        k=[l.split(b':',1)[1].strip() for l in h.split(b'\r\n') if l.lower().startswith(b'sec-websocket-key')][0]
        a=base64.b64encode(hashlib.sha1(k+b'258EAFA5-E914-47DA-95CA-C5AB0DC85B11').digest())
        c.sendall(b'HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: '+a+b'\r\n\r\n')
        if b'/corta' in h.split(b'\r\n')[0]:
            c.sendall(b'\x81\x02oi'); c.setsockopt(socket.SOL_SOCKET,socket.SO_LINGER,struct.pack('hh',1,0)); return
        while True:
            a,b=ler(c,2); n=b&127
            if n==126: n=struct.unpack('>H',ler(c,2))[0]
            elif n==127: n=struct.unpack('>Q',ler(c,8))[0]
            m=ler(c,4); d=bytearray(ler(c,n))
            for i in range(n): d[i]^=m[i&3]
            if a&15==8: return
            if a&15 in(9,10): continue
            c.sendall(bytes([a])+(bytes([n]) if n<126 else b'\x7e'+struct.pack('>H',n) if n<65536 else b'\x7f'+struct.pack('>Q',n))+bytes(d))
    except Exception: pass
    finally: c.close()
s=socket.socket(); s.bind(('127.0.0.1',int(sys.argv[1]))); s.listen(200)
while True: threading.Thread(target=cli,args=(s.accept()[0],),daemon=True).start()