//! @file netplay.h
//! @brief Multiplayer (team deathmatch) networking: protocol, UDP transport, hashing.
//! @details The server runs the authoritative simulation. Clients send input commands
//!          and receive per-tick snapshots of every soldier plus shot events.

#ifndef NETPLAY_H
#define NETPLAY_H

#define NET_PROTOCOL_VERSION 2				//!< Bump whenever packets or simulation rules change.
#define NET_DEFAULT_PORT 27150				//!< UDP port
//NET_DEFAULT_SERVER is in main.h (config.cpp needs it too)
#define NET_RELEASE_URL "github.com/Coldlapse/xopsHD/releases"

#define NET_SLOTS 12						//!< Soldiers in a match (fixed)
#define NET_TEAM_SIZE 6						//!< Soldiers per team (fixed)
#define NET_NAME_LEN 16						//!< Player name length (bytes, without terminator)
#define NET_MAX_SHOTS 32					//!< Shot events per snapshot
#define NET_MAX_PELLETS 16					//!< Pellets per shot event
#define NET_MAX_EVENTS 16					//!< Reliable events per snapshot
#define NET_EVENT_RING 128					//!< Reliable events kept on the server
#define NET_CMD_REDUNDANCY 4				//!< Input commands repeated in each input packet
#define NET_TIMEOUT_MS 8000					//!< Drop a peer after this long without packets
#define NET_CONNECT_TIMEOUT_MS 6000			//!< Give up connecting after this long
#define NET_MAX_PACKET 1400					//!< Keep packets under a typical MTU
#define NET_RESPAWN_TICKS (int)(3.0f*GAMEFPS)		//!< Respawn delay
#define NET_SPAWNPROTECT_TICKS (int)(2.0f*GAMEFPS)	//!< Spawn protection
#define NET_HUMAN_HP 100					//!< HP of every soldier

#define NET_TEAM_BLUE 1						//!< Team id of slots 0-5
#define NET_TEAM_GREEN 2					//!< Team id of slots 6-11

//! Packet types
enum NetPacketType
{
	NETPKT_HELLO = 1,		//!< client -> server: join request
	NETPKT_WELCOME,			//!< server -> client: accepted
	NETPKT_REJECT,			//!< server -> client: refused
	NETPKT_INPUT,			//!< client -> server: commands
	NETPKT_SNAPSHOT,		//!< server -> client: world state for one tick
	NETPKT_ROSTER,			//!< server -> client: names and scores
	NETPKT_BYE				//!< either way: leaving
};

//! Reject reasons
enum NetRejectReason
{
	NETREJ_NONE = 0,
	NETREJ_VERSION,			//!< Protocol mismatch
	NETREJ_EXEHASH,			//!< Executable is not the official release
	NETREJ_MAPHASH,			//!< Map data differs from the server
	NETREJ_FULL,			//!< All 12 slots are players
	NETREJ_SHUTDOWN,		//!< Server is closing
	NETREJ_TIMEOUT			//!< (client side) no answer
};

//! Reliable event types
enum NetEventType
{
	NETEV_KILL = 1,			//!< a = killer slot (255: none), b = victim slot, c = 1 if headshot
	NETEV_JOIN,				//!< a = slot
	NETEV_LEAVE,			//!< a = slot
	NETEV_TEAMSWITCH,		//!< a = old slot, b = new slot
	NETEV_MATCHEND,			//!< a = winning team (0: draw)
	NETEV_MATCHSTART		//!< new match
};

//! Command buttons
#define NETBTN_FORWARD		0x0001
#define NETBTN_BACK			0x0002
#define NETBTN_LEFT			0x0004
#define NETBTN_RIGHT		0x0008
#define NETBTN_WALK			0x0010
#define NETBTN_JUMP			0x0020		//!< pressed this tick
#define NETBTN_FIRE			0x0040		//!< held
#define NETBTN_FIREDOWN		0x0080		//!< pressed this tick
#define NETBTN_RELOAD		0x0100		//!< pressed this tick
#define NETBTN_SWITCH		0x0200		//!< pressed this tick
#define NETBTN_WEAPON1		0x0400		//!< pressed this tick
#define NETBTN_WEAPON2		0x0800		//!< pressed this tick
#define NETBTN_SHOTMODE		0x1000		//!< pressed this tick
#define NETBTN_ZOOM			0x2000		//!< pressed this tick

#pragma pack(push, 1)

//! One tick of player input
struct NetCmd
{
	unsigned short seq;		//!< command sequence number
	unsigned short buttons;	//!< NETBTN_*
	float rx;				//!< view yaw
	float ry;				//!< view pitch
};

//! One shot (gun or grenade) fired by a soldier
struct NetShot
{
	unsigned char human;		//!< slot
	unsigned char weapon;		//!< weapon parameter id
	signed char ex;				//!< spread x (GetRand result)
	signed char ey;				//!< spread y
	unsigned char pellets;		//!< pellet count (shotguns)
	float rx;					//!< aim yaw when fired (before recoil)
	float ry;					//!< aim pitch when fired (before recoil)
	unsigned char pa[NET_MAX_PELLETS];	//!< pellet angle index
	unsigned char pl[NET_MAX_PELLETS];	//!< pellet length index
};

//! Reliable event
struct NetEvent
{
	unsigned short seq;
	unsigned char type;
	unsigned char a, b, c;
};

//! Per-slot roster entry
struct NetRosterEntry
{
	unsigned char player;		//!< 1 if a human player controls the slot
	char name[NET_NAME_LEN];
	short kills;
	short deaths;
	short ping;
};

#pragma pack(pop)

//! @brief Little-endian packet writer
class NetWriter
{
public:
	unsigned char buf[NET_MAX_PACKET];
	int len;
	bool overflow;
	NetWriter();
	void Reset();
	void Bytes(const void *p, int n);
	void U8(int v);
	void U16(int v);
	void U32(unsigned int v);
	void F32(float v);
};

//! @brief Little-endian packet reader
class NetReader
{
	const unsigned char *buf;
	int len;
	int pos;
public:
	bool error;
	NetReader(const unsigned char *in_buf, int in_len);
	void Bytes(void *p, int n);
	int U8();
	int S8();
	int U16();
	int S16();
	unsigned int U32();
	float F32();
	int Remaining();
};

//! @brief IPv4 address (network byte order)
struct NetAddr
{
	unsigned int ip;
	unsigned short port;
};

//! @brief UDP socket (non-blocking)
class NetSocket
{
	unsigned int sock;
public:
	NetSocket();
	~NetSocket();
	bool Open(int port);
	void Close();
	bool IsOpen();
	bool SendTo(const NetAddr *addr, const void *data, int len);
	int RecvFrom(NetAddr *addr, void *data, int maxlen);
};

bool NetStartup();
void NetCleanup();
bool NetResolve(const char *host, int port, NetAddr *out_addr);
void NetParseHostPort(const char *in, char *host, int hostlen, int *port);
bool NetSameAddr(const NetAddr *a, const NetAddr *b);
unsigned int NetTimeMS();

void NetSHA256(const unsigned char *data, size_t len, unsigned char out[32]);
bool NetSHA256File(const char *fname, unsigned char out[32]);
bool NetGetExeHash(unsigned char out[32]);
void NetHashToHex(const unsigned char hash[32], char *out_hex);
bool NetHexToHash(const char *hex, unsigned char out[32]);

const char* NetRejectText(int reason);

//! TDM map description (shared by server and client)
struct NetMapPoint
{
	float x, y, z, r;
	signed char p1, p2, p3, p4;
};
int NetGetTDMMission();
const NetMapPoint* NetGetTDMPoints(int *count);
void NetGetSpawn(int slot, float *x, float *y, float *z, float *rx);
int NetGetSlotTeam(int slot);
int NetGetLoadout(int index);
const char* NetGetMapFile();

//! @brief Client-side connection (lives across scenes)
class NetClient
{
	NetSocket sock;
	NetAddr server;
	unsigned int connect_start;
	unsigned int last_hello;
	unsigned int last_recv;
	unsigned char exehash[32];
	unsigned char maphash[32];
	char name[NET_NAME_LEN+1];

public:
	int state;					//!< 0: idle  1: connecting  2: connected  3: failed
	int reject_reason;			//!< NETREJ_*
	char status[128];			//!< text for the menu
	int slot;					//!< assigned slot
	unsigned int welcome_tick;	//!< server tick at welcome

	NetClient();
	~NetClient();
	bool Connect(const char *address, const char *playername);
	void PollConnect();
	void Disconnect();
	bool IsConnected();
	void Send(const void *data, int len);
	int Receive(void *data, int maxlen);
	bool TimedOut();
	void Touch();
};

extern NetClient GameNetClient;		//!< Global client connection
extern bool NetServerMode;			//!< Started with -server
extern bool NetSessionActive;		//!< Keep running while the window is inactive
extern bool NetConsoleMode;			//!< Started with -server -console (hidden window, console output)

#ifndef H_LAYERLEVEL
 #define H_LAYERLEVEL 2		//!< Select include file.
#endif
#include "main.h"

#endif
