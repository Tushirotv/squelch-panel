# Imita Twitch, Kick e YouTube neste computador, para testar o plugin sem usar conta nenhuma.
# Uso: python api.py <porta>
import base64, hashlib, json, sys, threading, time
from datetime import datetime, timedelta, timezone
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

trava = threading.RLock()
E = {}


def zerar():
    E.clear()
    E.update(confidencial=False, acesso={}, renovar={}, n=0, renovacoes=0, pendente=2, desafio='', twitch={'title': 'antigo', 'game_id': '1'}, kick={},
             lives={}, videos={}, capas=[], pedidos=[], erro={}, leituras=0, cota=False, offline=False, revogados=0)


zerar()


def tokens(dono):
    E['n'] += 1
    a, r = f'acesso{E["n"]}', f'renovar{E["n"]}'
    E['acesso'][a] = dono
    E['renovar'][r] = dono
    return {'access_token': a, 'refresh_token': r, 'expires_in': '7200' if dono == 'kick' else 7200, 'token_type': 'bearer'}


def hora(s):
    return (datetime.now(timezone.utc) + timedelta(seconds=s)).strftime('%Y-%m-%dT%H:%M:%S.%fZ')


def fala(i, texto, s=0, tipo='textMessageEvent', **extra):
    return {'id': i, 'snippet': {'type': tipo, 'publishedAt': hora(s), 'displayMessage': texto, **extra},
            'authorDetails': {'channelId': 'UC' + i, 'displayName': '@Pessoa' + i, 'isChatModerator': i == 'm2', 'isChatOwner': False}}


class H(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def log_message(self, *a):
        pass

    def dizer(self, codigo, corpo=None):
        d = b'' if corpo is None else json.dumps(corpo).encode()
        self.send_response(codigo)
        self.send_header('Content-Type', 'application/json')
        self.send_header('Content-Length', str(len(d)))
        self.end_headers()
        self.wfile.write(d)

    def google(self, codigo, motivo):
        self.dizer(codigo, {'error': {'code': codigo, 'message': 'recusado', 'errors': [{'reason': motivo}]}})

    def dono(self):
        return E['acesso'].get(self.headers.get('Authorization', '').removeprefix('Bearer '))

    def tudo(self):
        u = urlparse(self.path)
        q = {k: v[0] for k, v in parse_qs(u.query).items()}
        bruto = self.rfile.read(int(self.headers.get('Content-Length') or 0))
        tipo = self.headers.get('Content-Type', '')
        corpo = {}
        if 'json' in tipo and bruto:
            corpo = json.loads(bruto)
        elif 'form' in tipo:
            corpo = {k: v[0] for k, v in parse_qs(bruto.decode()).items()}
        p, m = u.path, self.command
        if p == '/chat/liveChat/messages/stream' or p == '/yt/liveChat/messages/stream':
            return self.conversa(q)
        with trava:
            if p == '/controle':
                if corpo.get('zerar'):
                    zerar()
                if corpo.get('vencer'):
                    E['acesso'].clear()
                if corpo.get('revogar'):
                    E['acesso'].clear()
                    E['renovar'].clear()
                E.update({k: v for k, v in corpo.items() if k in E})
                return self.dizer(200, E)
            E['pedidos'].append(m + ' ' + p)
            if p in E['erro']:
                codigo, motivo = E['erro'][p]
                return self.google(codigo, motivo)
            if p.startswith('/img/'):
                d = base64.b64decode('iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP8z8BQDwAEhQGAhKmMIQAAAABJRU5ErkJggg==') if 'ruim' not in p else b'<html>'
                self.send_response(200)
                self.send_header('Content-Length', str(len(d)))
                self.end_headers()
                self.wfile.write(d)
                return
            if p.endswith('/revoke'):
                E['revogados'] += 1
                return self.dizer(200)
            if p == '/tw/device':
                if corpo.get('client_id') != 'appt' or corpo.get('scopes') != 'channel:manage:broadcast':
                    return self.dizer(400, {'message': 'invalid client'})
                return self.dizer(200, {'device_code': 'dev', 'user_code': 'ABCD', 'interval': 1, 'expires_in': 1800,
                                        'verification_uri': 'https://www.twitch.tv/activate?public=true&device-code=ABCD'})
            if p in ('/tw/token', '/ki/token', '/go/token'):
                return self.token(p, corpo)
            dono = self.dono()
            if (p.startswith('/helix') and (dono != 'twitch' or self.headers.get('Client-Id') != 'appt')) or \
               (p.startswith('/kapi') and dono != 'kick') or (p.startswith('/yt') and dono != 'google'):
                return self.dizer(401, {'message': 'invalid token'})
            return self.api(m, p, q, corpo, bruto, tipo)

    do_GET = do_POST = do_PATCH = do_PUT = tudo

    def token(self, p, c):
        dono = {'/tw/token': 'twitch', '/ki/token': 'kick', '/go/token': 'google'}[p]
        if dono != 'twitch' and c.get('client_secret') != 'segredo&=+':
            return self.dizer(401, {'error': 'invalid_client'})
        if c.get('grant_type') == 'refresh_token':
            E['renovacoes'] += 1
            time.sleep(0.1)
            if dono == 'twitch' and E['confidencial']:
                return self.dizer(400, {'status': 400, 'message': 'missing client secret'})
            if E['renovar'].get(c.get('refresh_token')) != dono:
                return self.dizer(400, {'error': 'invalid_grant'})
            if dono == 'google':  # o Google nao manda outro
                t = tokens(dono)
                E['renovar'].pop(t.pop('refresh_token'))
                return self.dizer(200, t)
            E['renovar'].pop(c['refresh_token'])  # vale uma vez so
            return self.dizer(200, tokens(dono))
        if dono == 'twitch':
            if E['pendente'] > 0:
                E['pendente'] -= 1
                return self.dizer(400, {'status': 400, 'message': 'authorization_pending'})
            return self.dizer(200, tokens(dono))
        prova = base64.urlsafe_b64encode(hashlib.sha256(c.get('code_verifier', '').encode()).digest()).rstrip(b'=').decode()
        volta = c.get('redirect_uri', '')
        certa = volta == 'http://localhost:48150/kick' if dono == 'kick' else volta.startswith('http://127.0.0.1:')
        if c.get('code') != 'co/d+i=go' or prova != E['desafio'] or not certa:
            return self.dizer(400, {'error': 'invalid_grant'})
        return self.dizer(200, tokens(dono))

    def api(self, m, p, q, c, bruto, tipo):
        if p == '/helix/users':
            return self.dizer(200, {'data': [{'id': '77', 'login': 'canal_t'}]})
        if p == '/helix/channels' and q.get('broadcaster_id') == '77':
            if m == 'PATCH':
                E['twitch'].update(c)
                return self.dizer(204)
            return self.dizer(200, {'data': [{'title': E['twitch']['title'], 'game_name': 'Escape from Tarkov'}]})
        if p in ('/helix/search/categories', '/kapi/v2/categories'):
            nome = q.get('query') or q.get('name')
            jogos = [('5', 'Escape from Tarkov: Arena'), ('491931', 'Escape from Tarkov')] + ([('9', 'Squad'), ('7', 'Counter-Strike')] if 'helix' in p else [('21', 'Squad: Kick'), ('22', 'Counter Strike')])
            return self.dizer(200, {'data': [{'id': i if 'helix' in p else int(i), 'name': n,
                                             'box_art_url' if 'helix' in p else 'thumbnail': 'http://' + self.headers['Host'] + '/img/' + ('ruim' if i == '9' else i) + '-52x72.jpg'}
                                            for i, n in jogos if nome.lower() in n.lower()]})
        if p == '/helix/streams':
            n = {'491931': 100, '9': 3}.get(q.get('game_id'), 0)
            return self.dizer(200, {'data': [{'viewer_count': 384 if n == 100 else 5}] * n})
        if p == '/kapi/v2/livestreams':
            return self.dizer(200, {'data': [{'viewer_count': 620}, {'viewer_count': 620}] if q.get('category_id') == '491931' else []})
        if p == '/kapi/v1/channels':
            if m == 'PATCH':
                E['kick'].update(c)
                return self.dizer(204)
            return self.dizer(200, {'data': [{'slug': 'canal-k', 'broadcaster_user_id': 88}]})
        if p == '/yt/channels':
            return self.dizer(200, {'items': [{'id': 'UC1', 'snippet': {'title': 'Canal Y ção'}}]})
        if p == '/yt/liveStreams':
            return self.dizer(200, {'items': [{'id': 's0', 'cdn': {'ingestionInfo': {'streamName': 'outra'}}},
                                              {'id': 's1', 'cdn': {'ingestionInfo': {'streamName': 'chave-y'}}}]})
        if p == '/yt/liveBroadcasts' and m == 'GET':
            return self.dizer(200, {'items': [v for v in E['lives'].values() if v['quando'] == q['broadcastStatus']]})
        if p == '/yt/liveBroadcasts':
            i = 'nova%d' % len(E['lives'])
            E['lives'][i] = {'id': i, 'quando': 'upcoming', 'snippet': c['snippet'], 'contentDetails': c['contentDetails']}
            E['videos'][i] = {'id': i, 'snippet': {**c['snippet'], 'tags': ['minha']}, 'status': {**c['status'], 'embeddable': True, 'license': 'youtube', 'publicStatsViewable': True}}
            return self.dizer(200, {'id': i})
        if p == '/yt/liveBroadcasts/bind':
            E['lives'][q['id']]['contentDetails']['boundStreamId'] = q['streamId']
            return self.dizer(200, {'id': q['id']})
        if p == '/yt/videos' and m == 'GET':
            v = E['videos'].get(q['id'])
            return self.dizer(200, {'items': [v] if v else []})
        if p == '/yt/videos':
            for parte in q['part'].split(','):
                E['videos'][c['id']][parte] = c[parte]  # o que nao veio some, como no YouTube
            return self.dizer(200, {'id': c['id']})
        if p == '/yt/up/thumbnails/set':
            E['capas'].append([q['videoId'], tipo, len(bruto)])
            return self.dizer(200, {'items': []})
        return self.dizer(404, {'message': 'nao existe ' + p})

    def conversa(self, q):
        with trava:
            if self.dono() != 'google':
                return self.dizer(401, {})
            if E['cota']:
                return self.google(403, 'quotaExceeded')
            E['leituras'] += 1
            n, offline = E['leituras'], E['offline']
        pagina = q.get('pageToken')
        if pagina is None:
            lotes = [[fala('v1', 'antiga', -600), fala('m1', 'primeira } { "aspas" \\ ção')], [fala('m2', 'segunda')]]
        elif offline:
            lotes = [[fala('f', '', tipo='chatEndedEvent')]]
        else:
            lotes = [[fala('m%d' % (n + 10), 'depois de ' + pagina), fala('x', '', tipo='messageDeletedEvent', messageDeletedDetails={'deletedMessageId': 'm1'}),
                      fala('y', '', tipo='userBannedEvent', userBannedDetails={'bannedUserDetails': {'channelId': 'UCm2'}}),
                      fala('s', 'R$ 10,00 de Ana', tipo='superChatEvent')]]
        dados = '[' + ',\n'.join(json.dumps({'nextPageToken': 'p%d-%d' % (n, i), 'items': l}, ensure_ascii=False, indent=1) for i, l in enumerate(lotes)) + '\n]'
        self.send_response(200)
        self.send_header('Content-Type', 'application/json')
        self.send_header('Transfer-Encoding', 'chunked')
        self.end_headers()
        d = dados.encode()
        try:
            for i in range(0, len(d), 37):  # corta em qualquer lugar, ate no meio de um acento
                parte = d[i:i + 37]
                self.wfile.write(b'%x\r\n%s\r\n' % (len(parte), parte))
                self.wfile.flush()
                time.sleep(0.005)
            time.sleep(1.0)
            self.wfile.write(b'0\r\n\r\n')
        except OSError:
            self.close_connection = True


ThreadingHTTPServer(('127.0.0.1', int(sys.argv[1])), H).serve_forever()
