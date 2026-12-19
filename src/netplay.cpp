//! @file netplay.cpp
//! @brief Multiplayer networking: UDP transport, packet helpers, SHA-256, TDM map data.

#include <windows.h>
#include <winsock.h>

#include "netplay.h"

NetClient GameNetClient;
bool NetServerMode = false;
bool NetSessionActive = false;
bool NetConsoleMode = false;

static int NetStartupCount = 0;

#include "netplay-tdm.inc"

//-----------------------------------------------------------------------------
// Packet writer / reader
//-----------------------------------------------------------------------------

NetWriter::NetWriter()
{
	Reset();
}

void NetWriter::Reset()
{
	len = 0;
	overflow = false;
}

void NetWriter::Bytes(const void *p, int n)
{
	if( len + n > NET_MAX_PACKET ){ overflow = true; return; }
	memcpy(&buf[len], p, n);
	len += n;
}

void NetWriter::U8(int v)
{
	unsigned char b = (unsigned char)v;
	Bytes(&b, 1);
}

void NetWriter::U16(int v)
{
	unsigned char b[2] = { (unsigned char)(v & 0xFF), (unsigned char)((v >> 8) & 0xFF) };
	Bytes(b, 2);
}

void NetWriter::U32(unsigned int v)
{
	unsigned char b[4] = { (unsigned char)(v & 0xFF), (unsigned char)((v >> 8) & 0xFF), (unsigned char)((v >> 16) & 0xFF), (unsigned char)((v >> 24) & 0xFF) };
	Bytes(b, 4);
}

void NetWriter::F32(float v)
{
	unsigned int u;
	memcpy(&u, &v, 4);
	U32(u);
}

NetReader::NetReader(const unsigned char *in_buf, int in_len)
{
	buf = in_buf;
	len = in_len;
	pos = 0;
	error = false;
}

void NetReader::Bytes(void *p, int n)
{
	if( (n < 0)||(pos + n > len) ){
		error = true;
		memset(p, 0, n > 0 ? n : 0);
		return;
	}
	memcpy(p, &buf[pos], n);
	pos += n;
}

int NetReader::U8()
{
	unsigned char b = 0;
	Bytes(&b, 1);
	return b;
}

int NetReader::S8()
{
	signed char b = 0;
	Bytes(&b, 1);
	return b;
}

int NetReader::U16()
{
	unsigned char b[2] = {0, 0};
	Bytes(b, 2);
	return b[0] | (b[1] << 8);
}

int NetReader::S16()
{
	return (short)U16();
}

unsigned int NetReader::U32()
{
	unsigned char b[4] = {0, 0, 0, 0};
	Bytes(b, 4);
	return (unsigned int)b[0] | ((unsigned int)b[1] << 8) | ((unsigned int)b[2] << 16) | ((unsigned int)b[3] << 24);
}

float NetReader::F32()
{
	unsigned int u = U32();
	float v;
	memcpy(&v, &u, 4);
	return v;
}

int NetReader::Remaining()
{
	return len - pos;
}

//-----------------------------------------------------------------------------
// Sockets
//-----------------------------------------------------------------------------

//ws2_32.dll is loaded at run time (no import library needed to build)
namespace {
typedef int (WINAPI *PFN_WSAStartup)(WORD, LPWSADATA);
typedef int (WINAPI *PFN_WSACleanup)(void);
typedef SOCKET (WINAPI *PFN_socket)(int, int, int);
typedef int (WINAPI *PFN_bind)(SOCKET, const struct sockaddr*, int);
typedef int (WINAPI *PFN_closesocket)(SOCKET);
typedef int (WINAPI *PFN_ioctlsocket)(SOCKET, long, u_long*);
typedef int (WINAPI *PFN_WSAIoctl)(SOCKET, DWORD, LPVOID, DWORD, LPVOID, DWORD, LPDWORD, LPVOID, LPVOID);
typedef int (WINAPI *PFN_setsockopt)(SOCKET, int, int, const char*, int);
typedef int (WINAPI *PFN_sendto)(SOCKET, const char*, int, int, const struct sockaddr*, int);
typedef int (WINAPI *PFN_recvfrom)(SOCKET, char*, int, int, struct sockaddr*, int*);
typedef struct hostent* (WINAPI *PFN_gethostbyname)(const char*);

HMODULE ws2dll = NULL;
PFN_WSAStartup pWSAStartup;
PFN_WSACleanup pWSACleanup;
PFN_socket psocket;
PFN_bind pbind;
PFN_closesocket pclosesocket;
PFN_ioctlsocket pioctlsocket;
PFN_WSAIoctl pWSAIoctl;
PFN_setsockopt psetsockopt;
PFN_sendto psendto;
PFN_recvfrom precvfrom;
PFN_gethostbyname pgethostbyname;

bool LoadWinsock()
{
	if( ws2dll != NULL ){ return true; }
	HMODULE dll = LoadLibraryA("ws2_32.dll");
	if( dll == NULL ){ return false; }
	pWSAStartup = (PFN_WSAStartup)GetProcAddress(dll, "WSAStartup");
	pWSACleanup = (PFN_WSACleanup)GetProcAddress(dll, "WSACleanup");
	psocket = (PFN_socket)GetProcAddress(dll, "socket");
	pbind = (PFN_bind)GetProcAddress(dll, "bind");
	pclosesocket = (PFN_closesocket)GetProcAddress(dll, "closesocket");
	pioctlsocket = (PFN_ioctlsocket)GetProcAddress(dll, "ioctlsocket");
	pWSAIoctl = (PFN_WSAIoctl)GetProcAddress(dll, "WSAIoctl");
	psetsockopt = (PFN_setsockopt)GetProcAddress(dll, "setsockopt");
	psendto = (PFN_sendto)GetProcAddress(dll, "sendto");
	precvfrom = (PFN_recvfrom)GetProcAddress(dll, "recvfrom");
	pgethostbyname = (PFN_gethostbyname)GetProcAddress(dll, "gethostbyname");
	if( !pWSAStartup || !pWSACleanup || !psocket || !pbind || !pclosesocket || !pioctlsocket || !psetsockopt || !psendto || !precvfrom || !pgethostbyname ){
		FreeLibrary(dll);
		return false;
	}
	ws2dll = dll;
	return true;
}

unsigned short ByteSwap16(unsigned short v)
{
	return (unsigned short)((v >> 8) | (v << 8));
}
}

bool NetStartup()
{
	if( NetStartupCount > 0 ){ NetStartupCount += 1; return true; }
	if( LoadWinsock() == false ){ return false; }
	WSADATA wsa;
	if( pWSAStartup(MAKEWORD(2, 2), &wsa) != 0 ){ return false; }
	NetStartupCount = 1;
	return true;
}

void NetCleanup()
{
	if( NetStartupCount <= 0 ){ return; }
	NetStartupCount -= 1;
	if( NetStartupCount == 0 ){ pWSACleanup(); }
}

static void NetAddrToSockaddr(const NetAddr *a, sockaddr_in *s)
{
	memset(s, 0, sizeof(sockaddr_in));
	s->sin_family = AF_INET;
	s->sin_addr.s_addr = a->ip;
	s->sin_port = a->port;
}

NetSocket::NetSocket()
{
	sock = (unsigned int)INVALID_SOCKET;
}

NetSocket::~NetSocket()
{
	Close();
}

bool NetSocket::Open(int port)
{
	Close();
	if( NetStartup() == false ){ return false; }

	SOCKET s = psocket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	if( s == INVALID_SOCKET ){ NetCleanup(); return false; }

	sockaddr_in local;
	memset(&local, 0, sizeof(local));
	local.sin_family = AF_INET;
	local.sin_addr.s_addr = 0;		//INADDR_ANY
	local.sin_port = ByteSwap16((unsigned short)port);
	if( pbind(s, (sockaddr*)&local, sizeof(local)) != 0 ){
		pclosesocket(s);
		NetCleanup();
		return false;
	}

	u_long nonblock = 1;
	pioctlsocket(s, FIONBIO, &nonblock);

	//Windows reports ICMP "port unreachable" as WSAECONNRESET on the next recv; turn that off.
	BOOL newbehavior = FALSE;
	DWORD bytes = 0;
	if( pWSAIoctl != NULL ){
		pWSAIoctl(s, 0x9800000C, &newbehavior, sizeof(newbehavior), NULL, 0, &bytes, NULL, NULL);	//SIO_UDP_CONNRESET
	}

	int bufsize = 256*1024;
	psetsockopt(s, SOL_SOCKET, SO_RCVBUF, (const char*)&bufsize, sizeof(bufsize));
	psetsockopt(s, SOL_SOCKET, SO_SNDBUF, (const char*)&bufsize, sizeof(bufsize));

	sock = (unsigned int)s;
	return true;
}

void NetSocket::Close()
{
	if( sock != (unsigned int)INVALID_SOCKET ){
		pclosesocket((SOCKET)sock);
		sock = (unsigned int)INVALID_SOCKET;
		NetCleanup();
	}
}

bool NetSocket::IsOpen()
{
	return sock != (unsigned int)INVALID_SOCKET;
}

bool NetSocket::SendTo(const NetAddr *addr, const void *data, int len)
{
	if( IsOpen() == false ){ return false; }
	sockaddr_in to;
	NetAddrToSockaddr(addr, &to);
	return psendto((SOCKET)sock, (const char*)data, len, 0, (sockaddr*)&to, sizeof(to)) == len;
}

int NetSocket::RecvFrom(NetAddr *addr, void *data, int maxlen)
{
	if( IsOpen() == false ){ return -1; }
	sockaddr_in from;
	int fromlen = sizeof(from);
	int r = precvfrom((SOCKET)sock, (char*)data, maxlen, 0, (sockaddr*)&from, &fromlen);
	if( r <= 0 ){ return -1; }
	if( addr != NULL ){
		addr->ip = from.sin_addr.s_addr;
		addr->port = from.sin_port;
	}
	return r;
}

bool NetResolve(const char *host, int port, NetAddr *out_addr)
{
	if( NetStartup() == false ){ return false; }

	bool ok = false;
	struct hostent *he = pgethostbyname(host);
	if( (he != NULL)&&(he->h_addrtype == AF_INET)&&(he->h_addr_list != NULL)&&(he->h_addr_list[0] != NULL) ){
		memcpy(&out_addr->ip, he->h_addr_list[0], 4);
		out_addr->port = ByteSwap16((unsigned short)port);
		ok = true;
	}
	NetCleanup();
	return ok;
}

void NetParseHostPort(const char *in, char *host, int hostlen, int *port)
{
	*port = NET_DEFAULT_PORT;
	strncpy(host, in, hostlen-1);
	host[hostlen-1] = '\0';
	char *colon = strrchr(host, ':');
	if( colon != NULL ){
		*colon = '\0';
		int p = atoi(colon+1);
		if( (0 < p)&&(p < 65536) ){ *port = p; }
	}
}

bool NetSameAddr(const NetAddr *a, const NetAddr *b)
{
	return (a->ip == b->ip)&&(a->port == b->port);
}

unsigned int NetTimeMS()
{
	return (unsigned int)GetTickCount();
}

//-----------------------------------------------------------------------------
// SHA-256
//-----------------------------------------------------------------------------

namespace {

const unsigned int SHA256K[64] = {
	0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
	0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
	0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
	0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
	0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
	0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
	0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
	0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
};

inline unsigned int ROR(unsigned int x, int n){ return (x >> n) | (x << (32 - n)); }

struct SHA256Ctx
{
	unsigned int h[8];
	unsigned char block[64];
	unsigned int blocklen;
	unsigned long long total;
};

void SHA256Init(SHA256Ctx *c)
{
	static const unsigned int init[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
	memcpy(c->h, init, sizeof(init));
	c->blocklen = 0;
	c->total = 0;
}

void SHA256Block(SHA256Ctx *c, const unsigned char *p)
{
	unsigned int w[64];
	for(int i=0; i<16; i++){
		w[i] = ((unsigned int)p[i*4] << 24) | ((unsigned int)p[i*4+1] << 16) | ((unsigned int)p[i*4+2] << 8) | (unsigned int)p[i*4+3];
	}
	for(int i=16; i<64; i++){
		unsigned int s0 = ROR(w[i-15], 7) ^ ROR(w[i-15], 18) ^ (w[i-15] >> 3);
		unsigned int s1 = ROR(w[i-2], 17) ^ ROR(w[i-2], 19) ^ (w[i-2] >> 10);
		w[i] = w[i-16] + s0 + w[i-7] + s1;
	}
	unsigned int a=c->h[0], b=c->h[1], cc=c->h[2], d=c->h[3], e=c->h[4], f=c->h[5], g=c->h[6], h=c->h[7];
	for(int i=0; i<64; i++){
		unsigned int S1 = ROR(e, 6) ^ ROR(e, 11) ^ ROR(e, 25);
		unsigned int ch = (e & f) ^ (~e & g);
		unsigned int t1 = h + S1 + ch + SHA256K[i] + w[i];
		unsigned int S0 = ROR(a, 2) ^ ROR(a, 13) ^ ROR(a, 22);
		unsigned int mj = (a & b) ^ (a & cc) ^ (b & cc);
		unsigned int t2 = S0 + mj;
		h = g; g = f; f = e; e = d + t1; d = cc; cc = b; b = a; a = t1 + t2;
	}
	c->h[0] += a; c->h[1] += b; c->h[2] += cc; c->h[3] += d;
	c->h[4] += e; c->h[5] += f; c->h[6] += g; c->h[7] += h;
}

void SHA256Update(SHA256Ctx *c, const unsigned char *p, size_t n)
{
	c->total += n;
	while( n > 0 ){
		unsigned int take = 64 - c->blocklen;
		if( take > n ){ take = (unsigned int)n; }
		memcpy(&c->block[c->blocklen], p, take);
		c->blocklen += take;
		p += take;
		n -= take;
		if( c->blocklen == 64 ){
			SHA256Block(c, c->block);
			c->blocklen = 0;
		}
	}
}

void SHA256Final(SHA256Ctx *c, unsigned char out[32])
{
	unsigned long long bits = c->total * 8;
	unsigned char pad = 0x80;
	SHA256Update(c, &pad, 1);
	unsigned char zero = 0;
	while( c->blocklen != 56 ){ SHA256Update(c, &zero, 1); }
	unsigned char lenb[8];
	for(int i=0; i<8; i++){ lenb[i] = (unsigned char)(bits >> (56 - i*8)); }
	SHA256Update(c, lenb, 8);
	for(int i=0; i<8; i++){
		out[i*4] = (unsigned char)(c->h[i] >> 24);
		out[i*4+1] = (unsigned char)(c->h[i] >> 16);
		out[i*4+2] = (unsigned char)(c->h[i] >> 8);
		out[i*4+3] = (unsigned char)(c->h[i]);
	}
}

}	//namespace

void NetSHA256(const unsigned char *data, size_t len, unsigned char out[32])
{
	SHA256Ctx c;
	SHA256Init(&c);
	SHA256Update(&c, data, len);
	SHA256Final(&c, out);
}

bool NetSHA256File(const char *fname, unsigned char out[32])
{
	FILE *fp = fopen(fname, "rb");
	if( fp == NULL ){ memset(out, 0, 32); return false; }
	SHA256Ctx c;
	SHA256Init(&c);
	unsigned char buf[16384];
	size_t n;
	while( (n = fread(buf, 1, sizeof(buf), fp)) > 0 ){
		SHA256Update(&c, buf, n);
	}
	fclose(fp);
	SHA256Final(&c, out);
	return true;
}

bool NetGetExeHash(unsigned char out[32])
{
	static bool cached = false;
	static unsigned char hash[32];
	if( cached == false ){
		char path[MAX_PATH];
		if( GetModuleFileNameA(NULL, path, MAX_PATH) == 0 ){ memset(out, 0, 32); return false; }
		if( NetSHA256File(path, hash) == false ){ memset(out, 0, 32); return false; }
		cached = true;
	}
	memcpy(out, hash, 32);
	return true;
}

void NetHashToHex(const unsigned char hash[32], char *out_hex)
{
	static const char *hex = "0123456789abcdef";
	for(int i=0; i<32; i++){
		out_hex[i*2] = hex[hash[i] >> 4];
		out_hex[i*2+1] = hex[hash[i] & 0x0F];
	}
	out_hex[64] = '\0';
}

bool NetHexToHash(const char *hex, unsigned char out[32])
{
	for(int i=0; i<32; i++){
		int v = 0;
		for(int j=0; j<2; j++){
			char ch = hex[i*2+j];
			v <<= 4;
			if( ('0' <= ch)&&(ch <= '9') ){ v |= ch - '0'; }
			else if( ('a' <= ch)&&(ch <= 'f') ){ v |= ch - 'a' + 10; }
			else if( ('A' <= ch)&&(ch <= 'F') ){ v |= ch - 'A' + 10; }
			else{ return false; }
		}
		out[i] = (unsigned char)v;
	}
	return true;
}

const char* NetRejectText(int reason)
{
	switch(reason){
		case NETREJ_VERSION: return "VERSION MISMATCH";
		case NETREJ_EXEHASH: return "UNOFFICIAL OR OUTDATED EXE";
		case NETREJ_MAPHASH: return "MAP DATA DIFFERS FROM SERVER";
		case NETREJ_FULL: return "SERVER IS FULL";
		case NETREJ_SHUTDOWN: return "SERVER CLOSED";
		case NETREJ_TIMEOUT: return "NO RESPONSE FROM SERVER";
	}
	return "CONNECTION FAILED";
}

//-----------------------------------------------------------------------------
// TDM map data
//-----------------------------------------------------------------------------

//! @brief Official mission id used for TDM (DUEL_EXT: data\map9)
int NetGetTDMMission()
{
	return 6;
}

const char* NetGetMapFile()
{
	return "data\\map9\\temp.bd1";
}

const NetMapPoint* NetGetTDMPoints(int *count)
{
	*count = sizeof(NetTDMPoints) / sizeof(NetMapPoint);
	return NetTDMPoints;
}

//! @brief Team id of a slot
int NetGetSlotTeam(int slot)
{
	if( slot < NET_TEAM_SIZE ){ return NET_TEAM_BLUE; }
	return NET_TEAM_GREEN;
}

//! @brief Spawn position of a slot (each slot has its own spot in the team's spawn room)
void NetGetSpawn(int slot, float *x, float *y, float *z, float *rx)
{
	static const float xs[NET_TEAM_SIZE] = {-135.0f, -80.0f, -30.0f, 30.0f, 80.0f, 135.0f};
	int i = slot % NET_TEAM_SIZE;
	*x = xs[i];
	*y = 5.0f;
	if( NetGetSlotTeam(slot) == NET_TEAM_BLUE ){
		*z = 432.0f;
		*rx = (float)M_PI;
	}
	else{
		*z = -432.0f;
		*rx = 0.0f;
	}
}

//! @brief Weapon of each hand: 0 = sidearm (DESERT EAGLE), 1 = primary (M4)
int NetGetLoadout(int index)
{
	if( index == 0 ){ return 5; }
	return 9;
}

//-----------------------------------------------------------------------------
// Client connection
//-----------------------------------------------------------------------------

NetClient::NetClient()
{
	state = 0;
	reject_reason = NETREJ_NONE;
	status[0] = '\0';
	slot = -1;
	welcome_tick = 0;
	connect_start = 0;
	last_hello = 0;
	last_recv = 0;
	name[0] = '\0';
	memset(&server, 0, sizeof(server));
}

NetClient::~NetClient()
{
	Disconnect();
}

//! @brief Start connecting (non-blocking; call PollConnect every frame)
bool NetClient::Connect(const char *address, const char *playername)
{
	Disconnect();

	char host[128];
	int port;
	NetParseHostPort(address, host, sizeof(host), &port);

	state = 3;
	reject_reason = NETREJ_NONE;
	if( NetResolve(host, port, &server) == false ){
		sprintf(status, "CANNOT FIND SERVER: %s", host);
		return false;
	}
	if( sock.Open(0) == false ){
		strcpy(status, "NETWORK ERROR (SOCKET)");
		return false;
	}

	NetGetExeHash(exehash);
	NetSHA256File(NetGetMapFile(), maphash);

	memset(name, 0, sizeof(name));
	strncpy(name, playername, NET_NAME_LEN);

	state = 1;
	connect_start = NetTimeMS();
	last_hello = 0;
	last_recv = connect_start;
	strcpy(status, "CONNECTING...");
	PollConnect();
	return true;
}

//! @brief Send HELLO until WELCOME/REJECT arrives
void NetClient::PollConnect()
{
	if( state != 1 ){ return; }

	unsigned int now = NetTimeMS();
	if( now - last_hello >= 500 ){
		NetWriter w;
		w.U8(NETPKT_HELLO);
		w.U16(NET_PROTOCOL_VERSION);
		w.Bytes(exehash, 32);
		w.Bytes(maphash, 32);
		w.Bytes(name, NET_NAME_LEN);
		sock.SendTo(&server, w.buf, w.len);
		last_hello = now;
	}

	unsigned char buf[NET_MAX_PACKET];
	NetAddr from;
	int n;
	while( (n = sock.RecvFrom(&from, buf, sizeof(buf))) > 0 ){
		if( NetSameAddr(&from, &server) == false ){ continue; }
		NetReader r(buf, n);
		int type = r.U8();
		if( type == NETPKT_WELCOME ){
			int version = r.U16();
			slot = r.U8();
			welcome_tick = r.U32();
			if( (r.error == false)&&(version == NET_PROTOCOL_VERSION) ){
				state = 2;
				last_recv = now;
				strcpy(status, "CONNECTED");
				return;
			}
		}
		if( type == NETPKT_REJECT ){
			reject_reason = r.U8();
			sock.Close();
			state = 3;
			strcpy(status, NetRejectText(reject_reason));
			return;
		}
	}

	if( now - connect_start > NET_CONNECT_TIMEOUT_MS ){
		sock.Close();
		state = 3;
		reject_reason = NETREJ_TIMEOUT;
		strcpy(status, NetRejectText(NETREJ_TIMEOUT));
	}
}

void NetClient::Disconnect()
{
	if( (state == 1)||(state == 2) ){
		unsigned char bye = NETPKT_BYE;
		for(int i=0; i<3; i++){ sock.SendTo(&server, &bye, 1); }
	}
	sock.Close();
	state = 0;
	slot = -1;
}

bool NetClient::IsConnected()
{
	return state == 2;
}

void NetClient::Send(const void *data, int len)
{
	if( state != 2 ){ return; }
	sock.SendTo(&server, data, len);
}

//! @brief Receive one packet from the server
//! @return bytes, or -1 when nothing is waiting
int NetClient::Receive(void *data, int maxlen)
{
	if( state != 2 ){ return -1; }
	NetAddr from;
	int n;
	while( (n = sock.RecvFrom(&from, data, maxlen)) > 0 ){
		if( NetSameAddr(&from, &server) ){
			last_recv = NetTimeMS();
			return n;
		}
	}
	return -1;
}

bool NetClient::TimedOut()
{
	if( state != 2 ){ return false; }
	return NetTimeMS() - last_recv > NET_TIMEOUT_MS;
}

void NetClient::Touch()
{
	last_recv = NetTimeMS();
}
