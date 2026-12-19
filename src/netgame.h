//! @file netgame.h
//! @brief Multiplayer team deathmatch: server and client game logic.

#ifndef NETGAME_H
#define NETGAME_H

#ifndef H_LAYERLEVEL
 #define H_LAYERLEVEL 3		//!< Select include file.
#endif
#include "main.h"


#define NETGAME_SNAPBUF 64			//!< client snapshot buffer (ticks)
#define NETGAME_FEED 6				//!< kill feed lines
#define NETGAME_FEED_TICKS (int)(6.0f*GAMEFPS)

//! @brief Server-side view of a connected player
struct NetPeer
{
	bool used;
	NetAddr addr;
	int slot;
	char name[NET_NAME_LEN+1];
	unsigned int lastrecv;			//!< NetTimeMS of the last packet
	unsigned int jointick;
	unsigned short lastcmdseq;		//!< last applied command
	bool havecmd;
	NetCmd lastcmd;					//!< held buttons are reused when a tick has no new command
	NetCmd queue[16];				//!< received, not yet applied (sorted by seq)
	int queuecount;
	unsigned short ackevent;		//!< highest reliable event the client processed
	int ping;						//!< ms
	int switchwait;					//!< ticks waited for an auto-balance move
};

//! @brief A received snapshot (client)
struct NetSnapshot
{
	bool valid;
	unsigned int tick;
	int yourslot;
	unsigned short playermask;
	int matchstate;
	int timeleft;
	int score[2];
	NetHumanState human[NET_SLOTS];
	int shots;
	NetShot shot[NET_MAX_SHOTS];
	int events;
	NetEvent event[NET_MAX_EVENTS];
};

//! @brief Kill feed line
struct NetFeedLine
{
	int killer;
	int victim;
	bool headshot;
	char killername[NET_NAME_LEN+1];
	char victimname[NET_NAME_LEN+1];
	int killerteam;
	int victimteam;
	int cnt;
};

//! @brief Team deathmatch session (server or client)
class NetGame
{
	int mode;						//!< 0: off  1: server  2: client
	class D3DGraphics *d3dg;

	//shared match state
	unsigned int tick;
	int matchstate;					//!< 0: playing  1: match over (intermission)
	int matchticks;					//!< ticks left in the match (or intermission)
	int score[2];
	NetRosterEntry roster[NET_SLOTS];
	unsigned short playermask;

	//server
	NetSocket sock;
	int port;
	int scorelimit;
	int timelimit_ticks;
	bool checkexehash;
	unsigned char exehash[32];
	unsigned char allowedhash[8][32];
	int allowedhashes;
	unsigned char maphash[32];
	NetPeer peers[NET_SLOTS];
	int slotpeer[NET_SLOTS];		//!< peer index, -1 for a bot
	int respawncnt[NET_SLOTS];
	int protectcnt[NET_SLOTS];
	NetEvent eventring[NET_EVENT_RING];
	unsigned short eventseq;
	NetShot tickshots[NET_MAX_SHOTS];
	int tickshotcount;
	int lastwinner;
	FILE *logfp;

	//client
	NetSnapshot *snapbuf;
	bool started;
	unsigned int nexttick;
	int waitcnt;
	unsigned short cmdseq;
	NetCmd cmdhistory[NET_CMD_REDUNDANCY];
	unsigned short lastevent;
	unsigned int lastsnaptick;
	int myslot;
	int myteam;
	int disconnectcnt;
	char centermsg[128];
	int centermsgcnt;
	NetFeedLine feed[NETGAME_FEED];
	int lastping;

	void ServerLog(const char *fmt, ...);
	void LoadServerConfig();
	void ServerReceive();
	void ServerHandleHello(const NetAddr *from, class NetReader *r);
	void ServerHandleInput(int peer, class NetReader *r);
	void ServerDropPeer(int peer, bool sendbye);
	void ServerApplyCommands();
	void ServerApplyCommand(int slot, const NetCmd *cmd, bool newcmd);
	void ServerSendSnapshots();
	void ServerSendRoster();
	void ServerAfterProcess();
	void ServerRebalance();
	void ServerStartMatch();
	void ServerConsole();
	void ServerPrintStatus();
	void ServerPrintPlayers();
	void PushEvent(int type, int a, int b, int c);
	int CountTeamPlayers(int team);
	int FindBotSlot(int team);
	void MakePlayerSlot(int slot, bool flag);
	void RespawnSlot(int slot);

	void ClientReceive();
	void ClientParseSnapshot(class NetReader *r);
	void ClientParseRoster(class NetReader *r);
	void ClientApplySnapshot(NetSnapshot *snap);
	void ClientHandleEvent(const NetEvent *ev);
	void AddFeed(int killer, int victim, bool headshot);
	void SetCenterMessage(const char *str);
	void SlotName(int slot, char *out);

public:
	bool ReturnToMultiplayerMenu;	//!< open the multiplayer screen when the menu comes back

	NetGame();
	~NetGame();
	int GetMode();
	bool StartServer(class D3DGraphics *in_d3dg);
	bool StartClient(class D3DGraphics *in_d3dg);
	void SetupMatch();
	void Stop();
	void ServerTick();
	void ClientSendCommand(unsigned short buttons, float rx, float ry);
	bool ClientTick(float *io_rx, float *io_ry);
	bool ClientDisconnected();
	int GetMySlot();
	bool IsSpawnProtected(int slot);
	void RenderHUD(bool showscores);
	void RenderServerInfo();
};

extern NetGame GameNet;

void NetUtf8ToGameText(const char *in, char *out, int outlen);

void NetConsoleOpen();
void NetConsolePrint(const char *str);
void NetConsoleClosed();

#endif
