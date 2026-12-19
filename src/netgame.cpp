//! @file netgame.cpp
//! @brief Multiplayer team deathmatch: server and client game logic.
//! @details
//!  Server tick:  apply player commands -> send snapshot (state before processing + shots since
//!                the last snapshot) -> ObjMgr.Process -> scoring -> bot AI -> respawns.
//!  Client tick:  send command -> take the next buffered snapshot -> overwrite every soldier,
//!                replay its shots -> ObjMgr.Process (damage disabled; HP comes from the server).

#include <stdarg.h>

#include "netgame.h"

extern ObjectManager ObjMgr;
extern AIcontrol HumanAI[MAX_HUMAN];

NetGame GameNet;

#define NETGAME_SERVER_INI "xopsHD-server.ini"
#define NETGAME_SERVER_LOG "xopsHD-server.log"

NetGame::NetGame()
{
	mode = 0;
	d3dg = NULL;
	snapbuf = NULL;
	ReturnToMultiplayerMenu = false;
	logfp = NULL;
	tick = 0;
}

NetGame::~NetGame()
{
	Stop();
}

int NetGame::GetMode()
{
	return mode;
}

//-----------------------------------------------------------------------------
// Common
//-----------------------------------------------------------------------------

//! @brief Convert UTF-8 text to the code page of the game's MS font (KO: 949, JA: 932)
void NetUtf8ToGameText(const char *in, char *out, int outlen)
{
	wchar_t wbuf[512];
	out[0] = '\0';
	if( MultiByteToWideChar(CP_UTF8, 0, in, -1, wbuf, 512) == 0 ){ return; }
	UINT cp = (GameConfig.GetLanguage() == 1) ? 949 : 932;
	if( WideCharToMultiByte(cp, 0, wbuf, -1, out, outlen, NULL, NULL) == 0 ){ out[0] = '\0'; }
}

//! @brief Reset scores, roster and per-slot counters
void NetGame::ServerStartMatch()
{
	score[0] = 0;
	score[1] = 0;
	matchstate = 0;
	matchticks = timelimit_ticks;
	for(int i=0; i<NET_SLOTS; i++){
		roster[i].kills = 0;
		roster[i].deaths = 0;
		respawncnt[i] = 0;
		protectcnt[i] = 0;
	}
}

//! @brief Respawn every soldier and give the loadout (server and client call this after LoadPointData)
void NetGame::SetupMatch()
{
	ObjMgr.SetNetMode(mode);
	for(int i=0; i<NET_SLOTS; i++){
		RespawnSlot(i);
	}
	if( mode == 1 ){
		for(int i=0; i<NET_SLOTS; i++){
			HumanAI[i].Init();
		}
	}
}

//! @brief Put a soldier back into its team's spawn room with full HP and the loadout
void NetGame::RespawnSlot(int slot)
{
	float x, y, z, rx;
	int weapons[TOTAL_HAVEWEAPON];
	NetGetSpawn(slot, &x, &y, &z, &rx);
	for(int i=0; i<TOTAL_HAVEWEAPON; i++){ weapons[i] = NetGetLoadout(i); }
	ObjMgr.NetRespawnHuman(slot, x, y, z, rx, NET_HUMAN_HP, weapons);
	ObjMgr.ChangeHaveWeapon(slot, 1);

	if( mode == 1 ){
		human *h = ObjMgr.GetHumanObject(slot);
		h->SetInvincibleFlag(true);
		protectcnt[slot] = NET_SPAWNPROTECT_TICKS;
		respawncnt[slot] = 0;
		if( slotpeer[slot] == -1 ){
			HumanAI[slot].Init();
		}
	}
}

bool NetGame::IsSpawnProtected(int slot)
{
	if( (slot < 0)||(NET_SLOTS <= slot) ){ return false; }
	return ObjMgr.GetHumanObject(slot)->GetInvincibleFlag();
}

void NetGame::Stop()
{
	if( mode == 1 ){
		for(int i=0; i<NET_SLOTS; i++){
			if( peers[i].used ){ ServerDropPeer(i, true); }
		}
		ServerLog("server stopped");
		NetConsoleClosed();
		sock.Close();
		if( logfp != NULL ){ fclose(logfp); logfp = NULL; }
	}
	if( mode == 2 ){
		if( GameNetClient.IsConnected() ){ strcpy(GameNetClient.status, "DISCONNECTED"); }
		GameNetClient.Disconnect();
		ReturnToMultiplayerMenu = true;
	}
	if( snapbuf != NULL ){
		delete [] snapbuf;
		snapbuf = NULL;
	}
	if( mode != 0 ){
		ObjMgr.SetNetMode(0);
	}
	mode = 0;
	NetSessionActive = NetServerMode;
#ifdef XOPS_TESTHOOKS
	if( getenv("XOPS_AUTOCONNECT") != NULL ){ NetSessionActive = true; }
#endif
}

void NetGame::SlotName(int slot, char *out)
{
	if( (slot < 0)||(NET_SLOTS <= slot) ){ strcpy(out, "WORLD"); return; }
	if( roster[slot].player ){
		memcpy(out, roster[slot].name, NET_NAME_LEN);
		out[NET_NAME_LEN] = '\0';
		for(int i=0; out[i] != '\0'; i++){
			if( ('a' <= out[i])&&(out[i] <= 'z') ){ out[i] = out[i] - 'a' + 'A'; }		//texture font has no lowercase
		}
		if( out[0] == '\0' ){ sprintf(out, "PLAYER %d", slot+1); }
	}
	else{
		sprintf(out, "BOT %d", slot+1);
	}
}

//-----------------------------------------------------------------------------
// Server
//-----------------------------------------------------------------------------

void NetGame::ServerLog(const char *fmt, ...)
{
	char line[600];
	SYSTEMTIME st;
	GetLocalTime(&st);
	int n = sprintf(line, "%04d-%02d-%02d %02d:%02d:%02d  ", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(line + n, sizeof(line) - n, fmt, ap);
	va_end(ap);
	line[sizeof(line)-1] = '\0';

	if( logfp != NULL ){
		fprintf(logfp, "%s\n", line);
		fflush(logfp);
	}
	if( NetConsoleMode ){
		NetConsolePrint(line + 11);		//console: time only
	}
}

//-----------------------------------------------------------------------------
// Server console (-server -console)
//-----------------------------------------------------------------------------

namespace {
CRITICAL_SECTION ConsoleLock;
bool ConsoleOpened = false;
HANDLE ConsoleOut = INVALID_HANDLE_VALUE;
char ConsoleQueue[8][128];
int ConsoleQueued = 0;
volatile LONG ConsoleQuitRequest = 0;
volatile LONG ConsoleStopped = 0;

DWORD WINAPI ConsoleInputThread(LPVOID)
{
	HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
	char buf[256];
	for(;;){
		DWORD got = 0;
		if( ReadConsoleA(in, buf, sizeof(buf)-1, &got, NULL) == FALSE ){ Sleep(200); continue; }
		buf[got] = '\0';
		for(int i=0; buf[i] != '\0'; i++){
			if( (buf[i] == '\r')||(buf[i] == '\n') ){ buf[i] = '\0'; break; }
		}
		EnterCriticalSection(&ConsoleLock);
		if( ConsoleQueued < 8 ){
			strncpy(ConsoleQueue[ConsoleQueued], buf, 127);
			ConsoleQueue[ConsoleQueued][127] = '\0';
			ConsoleQueued += 1;
		}
		LeaveCriticalSection(&ConsoleLock);
	}
	return 0;
}

BOOL WINAPI ConsoleCtrlHandler(DWORD type)
{
	InterlockedExchange(&ConsoleQuitRequest, 1);
	if( (type == CTRL_CLOSE_EVENT)||(type == CTRL_LOGOFF_EVENT)||(type == CTRL_SHUTDOWN_EVENT) ){
		//Windows ends the process when this returns: give the main loop time to tell the players
		for(int i=0; (i<40)&&(ConsoleStopped == 0); i++){ Sleep(100); }
	}
	return TRUE;
}
}

//! @brief Open the server console window
void NetConsoleOpen()
{
	if( ConsoleOpened ){ return; }
	if( AllocConsole() == FALSE ){ return; }
	InitializeCriticalSection(&ConsoleLock);
	ConsoleOut = GetStdHandle(STD_OUTPUT_HANDLE);
	SetConsoleTitleA(GAMENAME " - Multiplayer Server (console)");
	SetConsoleCtrlHandler(ConsoleCtrlHandler, TRUE);
	CreateThread(NULL, 0, ConsoleInputThread, NULL, 0, NULL);
	ConsoleOpened = true;
	NetConsolePrint("xops : Remastered multiplayer server. Type \"help\" for commands.");
}

void NetConsolePrint(const char *str)
{
	if( ConsoleOpened == false ){ return; }
	DWORD written;
	WriteConsoleA(ConsoleOut, str, (DWORD)strlen(str), &written, NULL);
	WriteConsoleA(ConsoleOut, "\r\n", 2, &written, NULL);
}

//! @brief The server has shut down (lets the close handler return)
void NetConsoleClosed()
{
	InterlockedExchange(&ConsoleStopped, 1);
}

void NetGame::ServerPrintStatus()
{
	int players = 0;
	for(int i=0; i<NET_SLOTS; i++){ if( peers[i].used ){ players += 1; } }
	int secs = matchticks / (int)GAMEFPS;
	char str[200];
	sprintf(str, "status: UDP %d  players %d/%d  BLUE %d - GREEN %d  %s %d:%02d", port, players, NET_SLOTS, score[0], score[1],
		(matchstate == 0) ? "time left" : "next match in", secs/60, secs%60);
	NetConsolePrint(str);
}

void NetGame::ServerPrintPlayers()
{
	char str[200];
	int n = 0;
	for(int i=0; i<NET_SLOTS; i++){
		if( peers[i].used == false ){ continue; }
		int slot = peers[i].slot;
		unsigned char *ip = (unsigned char*)&peers[i].addr.ip;
		sprintf(str, "  slot %2d  %-5s  %-16s  K %3d  D %3d  ping %4d  %d.%d.%d.%d", slot, NetGetSlotTeam(slot) == NET_TEAM_BLUE ? "BLUE" : "GREEN",
			peers[i].name, roster[slot].kills, roster[slot].deaths, peers[i].ping, ip[0], ip[1], ip[2], ip[3]);
		NetConsolePrint(str);
		n += 1;
	}
	if( n == 0 ){ NetConsolePrint("  no players"); }
}

//! @brief Console commands and the quit request
void NetGame::ServerConsole()
{
	if( ConsoleOpened == false ){ return; }

	if( ConsoleQuitRequest != 0 ){
		static bool posted = false;
		if( posted == false ){
			posted = true;
			NetConsolePrint("stopping...");
			PostQuitMessage(0);
		}
		return;
	}

	if( tick % (int)(60.0f*GAMEFPS) == 0 ){ ServerPrintStatus(); }

	char cmds[8][128];
	int count;
	EnterCriticalSection(&ConsoleLock);
	count = ConsoleQueued;
	memcpy(cmds, ConsoleQueue, sizeof(cmds));
	ConsoleQueued = 0;
	LeaveCriticalSection(&ConsoleLock);

	for(int i=0; i<count; i++){
		char *c = cmds[i];
		while( *c == ' ' ){ c++; }
		if( c[0] == '\0' ){ continue; }
		if( (strcmp(c, "help") == 0)||(strcmp(c, "?") == 0) ){
			NetConsolePrint("  status       players, score and time");
			NetConsolePrint("  players      connected players");
			NetConsolePrint("  kick <slot>  disconnect the player in that slot");
			NetConsolePrint("  restart      start a new match");
			NetConsolePrint("  quit         stop the server (also Ctrl+C or closing this window)");
		}
		else if( strcmp(c, "status") == 0 ){ ServerPrintStatus(); }
		else if( strcmp(c, "players") == 0 ){ ServerPrintPlayers(); }
		else if( strncmp(c, "kick ", 5) == 0 ){
			int slot = atoi(c + 5);
			bool done = false;
			if( (0 <= slot)&&(slot < NET_SLOTS)&&(slotpeer[slot] != -1) ){
				ServerLog("kick: %s (slot %d)", peers[slotpeer[slot]].name, slot);
				ServerDropPeer(slotpeer[slot], true);
				done = true;
			}
			if( done == false ){ NetConsolePrint("  no player in that slot (see \"players\")"); }
		}
		else if( strcmp(c, "restart") == 0 ){
			ServerStartMatch();
			for(int s=0; s<NET_SLOTS; s++){ RespawnSlot(s); }
			PushEvent(NETEV_MATCHSTART, 0, 0, 0);
			ServerLog("match restarted from the console");
		}
		else if( (strcmp(c, "quit") == 0)||(strcmp(c, "exit") == 0)||(strcmp(c, "stop") == 0) ){
			InterlockedExchange(&ConsoleQuitRequest, 1);
		}
		else{
			NetConsolePrint("  unknown command (type \"help\")");
		}
	}
}

//! @brief Read xopsHD-server.ini (created with defaults if missing)
void NetGame::LoadServerConfig()
{
	FILE *fp = fopen(NETGAME_SERVER_INI, "r");
	if( fp == NULL ){
		fp = fopen(NETGAME_SERVER_INI, "w");
		if( fp != NULL ){
			fprintf(fp, "[Server]\n");
			fprintf(fp, ";UDP port. Forward this port (UDP) on your router.\n");
			fprintf(fp, "Port = %d\n", NET_DEFAULT_PORT);
			fprintf(fp, "\n");
			fprintf(fp, ";A team wins when it reaches this many kills.\n");
			fprintf(fp, "ScoreLimit = 50\n");
			fprintf(fp, "\n");
			fprintf(fp, ";Match length in minutes.\n");
			fprintf(fp, "TimeLimit = 10\n");
			fprintf(fp, "\n");
			fprintf(fp, ";Only accept clients running an allowed xopsHD.exe (SHA-256 match).\n");
			fprintf(fp, ";The server's own exe is always allowed, so run the server with the official release exe.\n");
			fprintf(fp, ";  0: OFF\n");
			fprintf(fp, ";  1: ON (default)\n");
			fprintf(fp, "CheckExeHash = 1\n");
			fprintf(fp, "\n");
			fprintf(fp, ";Extra allowed exe hashes (SHA-256 hex), separated by commas. Up to 8.\n");
			fprintf(fp, "AllowedHashes = \n");
			fclose(fp);
		}
	}
	else{
		fclose(fp);
	}

	INIFileInterface ini;
	ini.LoadINIFile(NETGAME_SERVER_INI);
	port = ini.GetINIFileInt("Server", "Port", NET_DEFAULT_PORT, NULL);
	if( (port <= 0)||(65535 < port) ){ port = NET_DEFAULT_PORT; }
	scorelimit = ini.GetINIFileInt("Server", "ScoreLimit", 50, NULL);
	if( scorelimit < 1 ){ scorelimit = 50; }
	int minutes = ini.GetINIFileInt("Server", "TimeLimit", 10, NULL);
	if( minutes < 1 ){ minutes = 10; }
	timelimit_ticks = (int)(minutes * 60 * GAMEFPS);
	checkexehash = (ini.GetINIFileInt("Server", "CheckExeHash", 1, NULL) != 0);

	char hashes[1024];
	ini.GetINIFileString("Server", "AllowedHashes", "", hashes, sizeof(hashes));
	allowedhashes = 0;
	char *p = hashes;
	while( (*p != '\0')&&(allowedhashes < 8) ){
		while( (*p == ' ')||(*p == ',')||(*p == '\t') ){ p++; }
		if( strlen(p) < 64 ){ break; }
		if( NetHexToHash(p, allowedhash[allowedhashes]) ){ allowedhashes += 1; }
		p += 64;
	}
	ini.ReleaseINIFile();
}

bool NetGame::StartServer(D3DGraphics *in_d3dg)
{
	Stop();
	d3dg = in_d3dg;
	mode = 1;
	NetSessionActive = true;

	logfp = fopen(NETGAME_SERVER_LOG, "a");
	LoadServerConfig();
	NetGetExeHash(exehash);
	NetSHA256File(NetGetMapFile(), maphash);

	char hex[65];
	NetHashToHex(exehash, hex);
	ServerLog("server starting: port %d, protocol %d, exe sha256 %s", port, NET_PROTOCOL_VERSION, hex);

	if( sock.Open(port) == false ){
		ServerLog("cannot open UDP port %d", port);
		mode = 0;
		return false;
	}

	tick = 0;
	eventseq = 0;
	tickshotcount = 0;
	lastwinner = 0;
	playermask = 0;
	for(int i=0; i<NET_SLOTS; i++){
		peers[i].used = false;
		slotpeer[i] = -1;
		memset(&roster[i], 0, sizeof(NetRosterEntry));
	}
	ServerStartMatch();
	return true;
}

void NetGame::PushEvent(int type, int a, int b, int c)
{
	eventseq += 1;
	NetEvent *ev = &eventring[eventseq % NET_EVENT_RING];
	ev->seq = eventseq;
	ev->type = (unsigned char)type;
	ev->a = (unsigned char)a;
	ev->b = (unsigned char)b;
	ev->c = (unsigned char)c;
}

int NetGame::CountTeamPlayers(int team)
{
	int cnt = 0;
	for(int i=0; i<NET_SLOTS; i++){
		if( (slotpeer[i] != -1)&&(NetGetSlotTeam(i) == team) ){ cnt += 1; }
	}
	return cnt;
}

//! @brief Pick a bot slot of a team (prefers a dead bot)
int NetGame::FindBotSlot(int team)
{
	int found = -1;
	for(int i=0; i<NET_SLOTS; i++){
		if( slotpeer[i] != -1 ){ continue; }
		if( NetGetSlotTeam(i) != team ){ continue; }
		if( ObjMgr.GetHumanObject(i)->GetHP() <= 0 ){ return i; }
		if( found == -1 ){ found = i; }
	}
	return found;
}

void NetGame::MakePlayerSlot(int slot, bool flag)
{
	ObjMgr.SetNetPlayerFlag(slot, flag);
	if( flag ){ playermask |= (1 << slot); }
	else{ playermask &= ~(1 << slot); }
	roster[slot].player = flag ? 1 : 0;
}

void NetGame::ServerDropPeer(int peer, bool sendbye)
{
	NetPeer *p = &peers[peer];
	if( p->used == false ){ return; }
	if( sendbye ){
		unsigned char bye = NETPKT_BYE;
		sock.SendTo(&p->addr, &bye, 1);
	}
	int slot = p->slot;
	ServerLog("leave: %s (slot %d)", p->name, slot);
	p->used = false;
	if( (0 <= slot)&&(slot < NET_SLOTS) ){
		slotpeer[slot] = -1;
		MakePlayerSlot(slot, false);
		memset(roster[slot].name, 0, NET_NAME_LEN);
		roster[slot].kills = 0;
		roster[slot].deaths = 0;
		roster[slot].ping = 0;
		HumanAI[slot].Init();
		PushEvent(NETEV_LEAVE, slot, 0, 0);
	}
}

void NetGame::ServerHandleHello(const NetAddr *from, NetReader *r)
{
	int version = r->U16();
	unsigned char clientexe[32], clientmap[32];
	char name[NET_NAME_LEN+1];
	r->Bytes(clientexe, 32);
	r->Bytes(clientmap, 32);
	r->Bytes(name, NET_NAME_LEN);
	name[NET_NAME_LEN] = '\0';
	if( r->error ){ return; }

	//keep printable ASCII only
	for(int i=0; name[i] != '\0'; i++){
		if( (name[i] < 0x20)||(name[i] > 0x7E) ){ name[i] = '?'; }
	}

	//already connected? resend the welcome
	for(int i=0; i<NET_SLOTS; i++){
		if( peers[i].used && NetSameAddr(&peers[i].addr, from) ){
			NetWriter w;
			w.U8(NETPKT_WELCOME);
			w.U16(NET_PROTOCOL_VERSION);
			w.U8(peers[i].slot);
			w.U32(tick);
			sock.SendTo(from, w.buf, w.len);
			return;
		}
	}

	int reason = NETREJ_NONE;
	if( version != NET_PROTOCOL_VERSION ){
		reason = NETREJ_VERSION;
	}
	else if( checkexehash ){
		bool ok = (memcmp(clientexe, exehash, 32) == 0);
		for(int i=0; i<allowedhashes; i++){
			if( memcmp(clientexe, allowedhash[i], 32) == 0 ){ ok = true; }
		}
		if( ok == false ){ reason = NETREJ_EXEHASH; }
	}
	if( (reason == NETREJ_NONE)&&(memcmp(clientmap, maphash, 32) != 0) ){
		reason = NETREJ_MAPHASH;
	}

	//team with fewer players; a tie goes to the team with the lower score
	int team = NET_TEAM_BLUE;
	if( reason == NETREJ_NONE ){
		int blue = CountTeamPlayers(NET_TEAM_BLUE);
		int green = CountTeamPlayers(NET_TEAM_GREEN);
		if( green < blue ){ team = NET_TEAM_GREEN; }
		else if( (green == blue)&&(score[1] < score[0]) ){ team = NET_TEAM_GREEN; }
		if( FindBotSlot(team) == -1 ){
			team = (team == NET_TEAM_BLUE) ? NET_TEAM_GREEN : NET_TEAM_BLUE;
			if( FindBotSlot(team) == -1 ){ reason = NETREJ_FULL; }
		}
	}

	int peer = -1;
	if( reason == NETREJ_NONE ){
		for(int i=0; i<NET_SLOTS; i++){
			if( peers[i].used == false ){ peer = i; break; }
		}
		if( peer == -1 ){ reason = NETREJ_FULL; }
	}

	if( reason != NETREJ_NONE ){
		char hex[65];
		NetHashToHex(clientexe, hex);
		ServerLog("reject: %s reason %d (exe %s)", name, reason, hex);
		NetWriter w;
		w.U8(NETPKT_REJECT);
		w.U8(reason);
		sock.SendTo(from, w.buf, w.len);
		return;
	}

	int slot = FindBotSlot(team);
	NetPeer *p = &peers[peer];
	memset(p, 0, sizeof(NetPeer));
	p->used = true;
	p->addr = *from;
	p->slot = slot;
	strcpy(p->name, name);
	p->lastrecv = NetTimeMS();
	p->jointick = tick;
	slotpeer[slot] = peer;
	MakePlayerSlot(slot, true);
	memset(roster[slot].name, 0, NET_NAME_LEN);
	memcpy(roster[slot].name, name, strlen(name));
	roster[slot].kills = 0;
	roster[slot].deaths = 0;
	RespawnSlot(slot);
	PushEvent(NETEV_JOIN, slot, 0, 0);
	ServerLog("join: %s (slot %d, team %s)", name, slot, team == NET_TEAM_BLUE ? "BLUE" : "GREEN");

	NetWriter w;
	w.U8(NETPKT_WELCOME);
	w.U16(NET_PROTOCOL_VERSION);
	w.U8(slot);
	w.U32(tick);
	sock.SendTo(from, w.buf, w.len);
}

void NetGame::ServerHandleInput(int peer, NetReader *r)
{
	NetPeer *p = &peers[peer];
	int ack = r->U16();
	unsigned int snaptick = r->U32();
	int n = r->U8();
	if( r->error ){ return; }

	p->lastrecv = NetTimeMS();
	if( (unsigned short)(ack - p->ackevent) < 0x8000 ){ p->ackevent = (unsigned short)ack; }
	if( (snaptick <= tick)&&(tick - snaptick < 200) ){
		int rtt = (int)(tick - snaptick) * GAMEFRAMEMS;
		p->ping = (p->ping*3 + rtt) / 4;
		roster[p->slot].ping = (short)p->ping;
	}

	if( n > NET_CMD_REDUNDANCY ){ n = NET_CMD_REDUNDANCY; }
	for(int i=0; i<n; i++){
		NetCmd cmd;
		cmd.seq = (unsigned short)r->U16();
		cmd.buttons = (unsigned short)r->U16();
		cmd.rx = r->F32();
		cmd.ry = r->F32();
		if( r->error ){ return; }
		if( (cmd.rx != cmd.rx)||(cmd.ry != cmd.ry) ){ continue; }		//NaN

		//only commands newer than the last applied one
		if( p->havecmd && ((unsigned short)(cmd.seq - p->lastcmdseq) >= 0x8000 || cmd.seq == p->lastcmdseq) ){ continue; }
		bool dup = false;
		for(int j=0; j<p->queuecount; j++){
			if( p->queue[j].seq == cmd.seq ){ dup = true; break; }
		}
		if( dup ){ continue; }

		if( p->queuecount >= 16 ){
			//too far behind: drop the oldest
			for(int j=1; j<16; j++){ p->queue[j-1] = p->queue[j]; }
			p->queuecount = 15;
		}
		//insert sorted
		int pos = p->queuecount;
		while( (pos > 0)&&((short)(p->queue[pos-1].seq - cmd.seq) > 0) ){
			p->queue[pos] = p->queue[pos-1];
			pos--;
		}
		p->queue[pos] = cmd;
		p->queuecount += 1;
	}
}

void NetGame::ServerReceive()
{
	unsigned char buf[NET_MAX_PACKET];
	NetAddr from;
	int len;
	while( (len = sock.RecvFrom(&from, buf, sizeof(buf))) > 0 ){
		NetReader r(buf, len);
		int type = r.U8();

		int peer = -1;
		for(int i=0; i<NET_SLOTS; i++){
			if( peers[i].used && NetSameAddr(&peers[i].addr, &from) ){ peer = i; break; }
		}

		if( type == NETPKT_HELLO ){
			ServerHandleHello(&from, &r);
		}
		else if( peer != -1 ){
			if( type == NETPKT_INPUT ){ ServerHandleInput(peer, &r); }
			if( type == NETPKT_BYE ){ ServerDropPeer(peer, false); }
		}
	}

	//timeouts
	unsigned int now = NetTimeMS();
	for(int i=0; i<NET_SLOTS; i++){
		if( peers[i].used && (now - peers[i].lastrecv > NET_TIMEOUT_MS) ){
			ServerLog("timeout: %s", peers[i].name);
			ServerDropPeer(i, true);
		}
	}
}

//! @brief Apply one command to a soldier (same controls as single player)
void NetGame::ServerApplyCommand(int slot, const NetCmd *cmd, bool newcmd)
{
	human *h = ObjMgr.GetHumanObject(slot);
	if( h->GetHP() <= 0 ){ return; }
	if( matchstate != 0 ){ return; }

	float rx = cmd->rx;
	float ry = cmd->ry;
	if( ry > DegreeToRadian(70) ){ ry = DegreeToRadian(70); }
	if( ry < DegreeToRadian(-70) ){ ry = DegreeToRadian(-70); }
	h->SetRxRy(rx, ry);

	int b = cmd->buttons;
	if( b & NETBTN_FORWARD ){ ObjMgr.MoveForward(slot); }
	else if( b & NETBTN_BACK ){ ObjMgr.MoveBack(slot); }
	if( b & NETBTN_LEFT ){ ObjMgr.MoveLeft(slot); }
	else if( b & NETBTN_RIGHT ){ ObjMgr.MoveRight(slot); }
	if( b & NETBTN_WALK ){ ObjMgr.MoveWalk(slot); }

	//held fire (automatic weapons) also repeats on ticks without a new command
	bool fire;
	if( h->GetWeaponBlazingmode() ){ fire = (b & NETBTN_FIRE) != 0; }
	else{ fire = newcmd && ((b & NETBTN_FIREDOWN) != 0); }
	if( fire ){
		if( IsSpawnProtected(slot) ){
			//shooting ends spawn protection
			h->SetInvincibleFlag(false);
			protectcnt[slot] = 0;
		}
		ObjMgr.ShotWeapon(slot);
	}

	if( newcmd == false ){ return; }
	if( b & NETBTN_JUMP ){ ObjMgr.MoveJump(slot); }
	if( b & NETBTN_RELOAD ){ ObjMgr.ReloadWeapon(slot); }
	if( b & NETBTN_SWITCH ){ ObjMgr.ChangeHaveWeapon(slot, -1); }
	if( b & NETBTN_WEAPON1 ){ ObjMgr.ChangeHaveWeapon(slot, 0); }
	if( b & NETBTN_WEAPON2 ){ ObjMgr.ChangeHaveWeapon(slot, 1); }
	if( b & NETBTN_SHOTMODE ){ ObjMgr.ChangeWeaponID(slot); }
	if( b & NETBTN_ZOOM ){ ObjMgr.ChangeScopeMode(slot); }
}

void NetGame::ServerApplyCommands()
{
	for(int i=0; i<NET_SLOTS; i++){
		NetPeer *p = &peers[i];
		if( p->used == false ){ continue; }
		int slot = p->slot;

		if( p->queuecount == 0 ){
			if( p->havecmd ){ ServerApplyCommand(slot, &p->lastcmd, false); }
			continue;
		}

		//apply up to 3 queued commands per tick (catches up after a lag spike)
		int n = p->queuecount;
		if( n > 3 ){
			//skip old ones but keep their edge buttons
			unsigned short edges = 0;
			for(int j=0; j<n-3; j++){ edges |= p->queue[j].buttons; }
			for(int j=n-3; j<n; j++){ p->queue[j-(n-3)] = p->queue[j]; }
			p->queuecount = 3;
			p->queue[0].buttons |= (edges & (NETBTN_JUMP|NETBTN_RELOAD|NETBTN_SWITCH|NETBTN_WEAPON1|NETBTN_WEAPON2|NETBTN_SHOTMODE|NETBTN_ZOOM));
			n = 3;
		}
		for(int j=0; j<n; j++){
			ServerApplyCommand(slot, &p->queue[j], true);
			p->lastcmd = p->queue[j];
			p->lastcmdseq = p->queue[j].seq;
			p->havecmd = true;
		}
		p->queuecount = 0;
	}
}

void NetGame::ServerSendSnapshots()
{
	NetHumanState states[NET_SLOTS];
	for(int i=0; i<NET_SLOTS; i++){
		ObjMgr.NetGetHumanState(i, &states[i]);
	}

	//shots fired since the last snapshot (AI shots from the previous tick, player shots from this tick)
	NetShot shots[NET_MAX_SHOTS];
	int shotcount = ObjMgr.NetTakeShots(shots, NET_MAX_SHOTS);

	int timeleft = matchticks / (int)GAMEFPS;

	for(int pi=0; pi<NET_SLOTS; pi++){
		NetPeer *p = &peers[pi];
		if( p->used == false ){ continue; }

		NetWriter w;
		w.U8(NETPKT_SNAPSHOT);
		w.U32(tick);
		w.U8(p->slot);
		w.U16(playermask);
		w.U16(p->lastcmdseq);
		w.U8(matchstate);
		w.U16(timeleft);
		w.U16(score[0]);
		w.U16(score[1]);
		for(int i=0; i<NET_SLOTS; i++){
			w.Bytes(&states[i], sizeof(NetHumanState));
		}
		//shots that fit (keep room for the event count and a few events)
		int sendshots = 0;
		int shotroom = NET_MAX_PACKET - w.len - 1 - 1 - 4*(int)sizeof(NetEvent);
		for(int i=0; i<shotcount; i++){
			int need = 13 + ((shots[i].pellets > 1) ? shots[i].pellets*2 : 0);
			if( need > shotroom ){ break; }
			shotroom -= need;
			sendshots += 1;
		}
		w.U8(sendshots);
		for(int i=0; i<sendshots; i++){
			w.U8(shots[i].human);
			w.U8(shots[i].weapon);
			w.U8((unsigned char)shots[i].ex);
			w.U8((unsigned char)shots[i].ey);
			w.U8(shots[i].pellets);
			w.F32(shots[i].rx);
			w.F32(shots[i].ry);
			if( shots[i].pellets > 1 ){
				w.Bytes(shots[i].pa, shots[i].pellets);
				w.Bytes(shots[i].pl, shots[i].pellets);
			}
		}

		//reliable events the client has not acknowledged yet
		int start = (unsigned short)(p->ackevent + 1);
		int count = (unsigned short)(eventseq - p->ackevent);
		if( count > NET_EVENT_RING ){ count = 0; }		//far behind: skip (only cosmetic)
		if( count > NET_MAX_EVENTS ){ count = NET_MAX_EVENTS; }
		int room = (NET_MAX_PACKET - w.len - 1) / (int)sizeof(NetEvent);
		if( count > room ){ count = room; }
		if( count < 0 ){ count = 0; }
		w.U8(count);
		for(int i=0; i<count; i++){
			unsigned short seq = (unsigned short)(start + i);
			w.Bytes(&eventring[seq % NET_EVENT_RING], sizeof(NetEvent));
		}

		if( w.overflow == false ){
			sock.SendTo(&p->addr, w.buf, w.len);
		}
	}
}

void NetGame::ServerSendRoster()
{
	NetWriter w;
	w.U8(NETPKT_ROSTER);
	for(int i=0; i<NET_SLOTS; i++){
		w.Bytes(&roster[i], sizeof(NetRosterEntry));
	}
	for(int pi=0; pi<NET_SLOTS; pi++){
		if( peers[pi].used ){ sock.SendTo(&peers[pi].addr, w.buf, w.len); }
	}
}

//! @brief Scoring, respawns and match flow after ObjMgr.Process
void NetGame::ServerAfterProcess()
{
	int killer[32], victim[32], headshot[32];
	int kills = ObjMgr.NetTakeKills(killer, victim, headshot, 32);
	for(int i=0; i<kills; i++){
		int v = victim[i];
		int k = killer[i];
		if( (v < 0)||(NET_SLOTS <= v) ){ continue; }
		roster[v].deaths += 1;
		respawncnt[v] = NET_RESPAWN_TICKS;
		if( (0 <= k)&&(k < NET_SLOTS)&&(k != v)&&(NetGetSlotTeam(k) != NetGetSlotTeam(v)) ){
			roster[k].kills += 1;
			if( matchstate == 0 ){ score[NetGetSlotTeam(k) == NET_TEAM_BLUE ? 0 : 1] += 1; }
		}
		else{
			k = 255;
		}
		PushEvent(NETEV_KILL, k, v, headshot[i]);
		{
			char kn[NET_NAME_LEN+1], vn[NET_NAME_LEN+1];
			SlotName(k, kn);
			SlotName(v, vn);
			ServerLog("kill: %s -> %s%s  (BLUE %d - GREEN %d)", kn, vn, headshot[i] ? " (HS)" : "", score[0], score[1]);
		}
	}

	//respawn and spawn protection
	for(int i=0; i<NET_SLOTS; i++){
		human *h = ObjMgr.GetHumanObject(i);
		if( protectcnt[i] > 0 ){
			protectcnt[i] -= 1;
			if( protectcnt[i] == 0 ){ h->SetInvincibleFlag(false); }
		}
		if( h->GetHP() <= 0 ){
			if( respawncnt[i] == 0 ){ respawncnt[i] = NET_RESPAWN_TICKS; }
			respawncnt[i] -= 1;
			if( (respawncnt[i] <= 0)&&(matchstate == 0) ){
				RespawnSlot(i);
			}
		}
	}

	//match flow
	if( matchstate == 0 ){
		matchticks -= 1;
		int winner = -1;
		if( score[0] >= scorelimit ){ winner = NET_TEAM_BLUE; }
		else if( score[1] >= scorelimit ){ winner = NET_TEAM_GREEN; }
		else if( matchticks <= 0 ){
			if( score[0] > score[1] ){ winner = NET_TEAM_BLUE; }
			else if( score[1] > score[0] ){ winner = NET_TEAM_GREEN; }
			else{ winner = 0; }
		}
		if( winner != -1 ){
			matchstate = 1;
			matchticks = (int)(10.0f*GAMEFPS);
			lastwinner = winner;
			PushEvent(NETEV_MATCHEND, winner, 0, 0);
			ServerLog("match over: BLUE %d - GREEN %d", score[0], score[1]);
		}
	}
	else{
		matchticks -= 1;
		if( matchticks <= 0 ){
			ServerStartMatch();
			for(int i=0; i<NET_SLOTS; i++){ RespawnSlot(i); }
			PushEvent(NETEV_MATCHSTART, 0, 0, 0);
		}
	}
}

//! @brief Keep the number of players per team within one of each other
void NetGame::ServerRebalance()
{
	int blue = CountTeamPlayers(NET_TEAM_BLUE);
	int green = CountTeamPlayers(NET_TEAM_GREEN);
	int from, to;
	if( blue - green >= 2 ){ from = NET_TEAM_BLUE; to = NET_TEAM_GREEN; }
	else if( green - blue >= 2 ){ from = NET_TEAM_GREEN; to = NET_TEAM_BLUE; }
	else{
		for(int i=0; i<NET_SLOTS; i++){ peers[i].switchwait = 0; }
		return;
	}

	//move the most recently joined player of the bigger team; wait for them to die (max 10 s)
	int best = -1;
	for(int i=0; i<NET_SLOTS; i++){
		if( peers[i].used == false ){ continue; }
		if( NetGetSlotTeam(peers[i].slot) != from ){ continue; }
		if( (best == -1)||(peers[i].jointick > peers[best].jointick) ){ best = i; }
	}
	if( best == -1 ){ return; }
	NetPeer *p = &peers[best];
	p->switchwait += 1;
	bool dead = (ObjMgr.GetHumanObject(p->slot)->GetHP() <= 0);
	if( (dead == false)&&(p->switchwait < (int)(10.0f*GAMEFPS)) ){ return; }

	int newslot = FindBotSlot(to);
	if( newslot == -1 ){ return; }
	int oldslot = p->slot;

	slotpeer[oldslot] = -1;
	MakePlayerSlot(oldslot, false);
	NetRosterEntry entry = roster[oldslot];
	memset(roster[oldslot].name, 0, NET_NAME_LEN);
	roster[oldslot].kills = 0;
	roster[oldslot].deaths = 0;
	roster[oldslot].ping = 0;
	if( ObjMgr.GetHumanObject(oldslot)->GetHP() > 0 ){ HumanAI[oldslot].Init(); }

	p->slot = newslot;
	p->switchwait = 0;
	p->havecmd = false;
	p->queuecount = 0;
	slotpeer[newslot] = best;
	MakePlayerSlot(newslot, true);
	memcpy(roster[newslot].name, entry.name, NET_NAME_LEN);
	roster[newslot].kills = entry.kills;
	roster[newslot].deaths = entry.deaths;
	roster[newslot].ping = entry.ping;
	RespawnSlot(newslot);
	PushEvent(NETEV_TEAMSWITCH, oldslot, newslot, 0);
	ServerLog("auto balance: %s slot %d -> %d", p->name, oldslot, newslot);
}

void NetGame::ServerTick()
{
	if( mode != 1 ){ return; }

	ServerConsole();
	ServerReceive();
	ServerApplyCommands();
	ServerSendSnapshots();
	if( tick % 15 == 0 ){ ServerSendRoster(); }

	//simulation
	ObjMgr.Process(-1, false, false);
	ServerAfterProcess();

	//bots (their shots are sent with the next snapshot)
	if( matchstate == 0 ){
		for(int i=0; i<NET_SLOTS; i++){
			if( slotpeer[i] != -1 ){ continue; }
			HumanAI[i].Process();
		}
	}

	ServerRebalance();
#ifdef XOPS_TESTHOOKS
	if( tick % 150 == 0 ){
		char line[512] = "";
		for(int i=0; i<NET_SLOTS; i++){
			float x, y, z;
			human *h = ObjMgr.GetHumanObject(i);
			h->GetPosData(&x, &y, &z, NULL);
			sprintf(line + strlen(line), " %d:(%.0f,%.0f,%.0f hp%d)", i, x, y, z, h->GetHP());
		}
		ServerLog("pos%s", line);
	}
#endif
	tick += 1;
}

//-----------------------------------------------------------------------------
// Client
//-----------------------------------------------------------------------------

bool NetGame::StartClient(D3DGraphics *in_d3dg)
{
	Stop();
	if( GameNetClient.IsConnected() == false ){ return false; }
	d3dg = in_d3dg;
	mode = 2;
	NetSessionActive = true;

	snapbuf = new NetSnapshot[NETGAME_SNAPBUF];
	for(int i=0; i<NETGAME_SNAPBUF; i++){ snapbuf[i].valid = false; }
	started = false;
	nexttick = 0;
	waitcnt = 0;
	cmdseq = 0;
	memset(cmdhistory, 0, sizeof(cmdhistory));
	lastevent = 0;
	lastsnaptick = 0;
	myslot = GameNetClient.slot;
	myteam = NetGetSlotTeam(myslot);
	disconnectcnt = 0;
	centermsg[0] = '\0';
	centermsgcnt = 0;
	lastping = 0;
	matchstate = 0;
	matchticks = 0;
	score[0] = 0;
	score[1] = 0;
	playermask = 0;
	tick = 0;
	for(int i=0; i<NET_SLOTS; i++){ memset(&roster[i], 0, sizeof(NetRosterEntry)); }
	for(int i=0; i<NETGAME_FEED; i++){ feed[i].cnt = 0; }
	GameNetClient.Touch();
	return true;
}

int NetGame::GetMySlot()
{
	return myslot;
}

bool NetGame::ClientDisconnected()
{
	return (mode == 2)&&(disconnectcnt > (int)(3.0f*GAMEFPS));
}

void NetGame::SetCenterMessage(const char *str)
{
	strncpy(centermsg, str, sizeof(centermsg)-1);
	centermsg[sizeof(centermsg)-1] = '\0';
	centermsgcnt = (int)(4.0f*GAMEFPS);
}

void NetGame::AddFeed(int killer, int victim, bool headshot)
{
	for(int i=NETGAME_FEED-1; i>0; i--){ feed[i] = feed[i-1]; }
	NetFeedLine *f = &feed[0];
	f->killer = killer;
	f->victim = victim;
	f->headshot = headshot;
	SlotName(killer, f->killername);
	SlotName(victim, f->victimname);
	f->killerteam = (killer < NET_SLOTS) ? NetGetSlotTeam(killer) : 0;
	f->victimteam = NetGetSlotTeam(victim);
	f->cnt = NETGAME_FEED_TICKS;
}

//! @brief Send this tick's command (with the last few for loss recovery)
void NetGame::ClientSendCommand(unsigned short buttons, float rx, float ry)
{
	if( mode != 2 ){ return; }
	cmdseq += 1;
	for(int i=NET_CMD_REDUNDANCY-1; i>0; i--){ cmdhistory[i] = cmdhistory[i-1]; }
	cmdhistory[0].seq = cmdseq;
	cmdhistory[0].buttons = buttons;
	cmdhistory[0].rx = rx;
	cmdhistory[0].ry = ry;

	int n = (cmdseq < NET_CMD_REDUNDANCY) ? cmdseq : NET_CMD_REDUNDANCY;
	NetWriter w;
	w.U8(NETPKT_INPUT);
	w.U16(lastevent);
	w.U32(lastsnaptick);
	w.U8(n);
	for(int i=0; i<n; i++){
		w.U16(cmdhistory[i].seq);
		w.U16(cmdhistory[i].buttons);
		w.F32(cmdhistory[i].rx);
		w.F32(cmdhistory[i].ry);
	}
	GameNetClient.Send(w.buf, w.len);
}

void NetGame::ClientParseSnapshot(NetReader *r)
{
	unsigned int t = r->U32();
	if( started && ((int)(t - nexttick) < 0) ){ return; }		//too old
	NetSnapshot *s = &snapbuf[t % NETGAME_SNAPBUF];
	s->tick = t;
	s->yourslot = r->U8();
	s->playermask = (unsigned short)r->U16();
	r->U16();		//last applied command (unused for now)
	s->matchstate = r->U8();
	s->timeleft = r->U16();
	s->score[0] = r->U16();
	s->score[1] = r->U16();
	for(int i=0; i<NET_SLOTS; i++){
		r->Bytes(&s->human[i], sizeof(NetHumanState));
	}
	s->shots = r->U8();
	if( s->shots > NET_MAX_SHOTS ){ r->error = true; }
	for(int i=0; (i<s->shots)&&(r->error == false); i++){
		NetShot *sh = &s->shot[i];
		memset(sh, 0, sizeof(NetShot));
		sh->human = (unsigned char)r->U8();
		sh->weapon = (unsigned char)r->U8();
		sh->ex = (signed char)r->S8();
		sh->ey = (signed char)r->S8();
		sh->pellets = (unsigned char)r->U8();
		sh->rx = r->F32();
		sh->ry = r->F32();
		if( sh->pellets > NET_MAX_PELLETS ){ r->error = true; break; }
		if( sh->pellets > 1 ){
			r->Bytes(sh->pa, sh->pellets);
			r->Bytes(sh->pl, sh->pellets);
		}
	}
	s->events = r->U8();
	if( s->events > NET_MAX_EVENTS ){ r->error = true; }
	for(int i=0; (i<s->events)&&(r->error == false); i++){
		r->Bytes(&s->event[i], sizeof(NetEvent));
	}
	s->valid = (r->error == false);
	if( s->valid ){
		if( (int)(t - lastsnaptick) > 0 ){ lastsnaptick = t; }
		if( started == false ){
			started = true;
			nexttick = t;
			waitcnt = 0;
		}
	}
}

void NetGame::ClientParseRoster(NetReader *r)
{
	NetRosterEntry tmp[NET_SLOTS];
	for(int i=0; i<NET_SLOTS; i++){
		r->Bytes(&tmp[i], sizeof(NetRosterEntry));
	}
	if( r->error ){ return; }
	memcpy(roster, tmp, sizeof(roster));
	lastping = roster[myslot].ping;
}

void NetGame::ClientReceive()
{
	unsigned char buf[NET_MAX_PACKET];
	int len;
	while( (len = GameNetClient.Receive(buf, sizeof(buf))) > 0 ){
		NetReader r(buf, len);
		int type = r.U8();
		if( type == NETPKT_SNAPSHOT ){ ClientParseSnapshot(&r); }
		if( type == NETPKT_ROSTER ){ ClientParseRoster(&r); }
		if( type == NETPKT_BYE ){
			SetCenterMessage("SERVER CLOSED");
			disconnectcnt = 1;
			GameNetClient.Disconnect();
			strcpy(GameNetClient.status, "THE SERVER WAS CLOSED");
		}
	}
	if( GameNetClient.TimedOut() ){
		SetCenterMessage("CONNECTION LOST");
		disconnectcnt = 1;
		GameNetClient.Disconnect();
		strcpy(GameNetClient.status, "CONNECTION LOST (TIMEOUT)");
	}
}

void NetGame::ClientHandleEvent(const NetEvent *ev)
{
	char str[128];
	char name[NET_NAME_LEN+1];
	switch(ev->type){
		case NETEV_KILL:
			AddFeed(ev->a, ev->b, ev->c != 0);
			if( ev->b < NET_SLOTS ){ ObjMgr.NetLogKill(ev->a < NET_SLOTS ? ev->a : -1, ev->b); }
			break;
		case NETEV_JOIN:
			SlotName(ev->a, name);
			if( roster[ev->a].player == 0 ){ strcpy(name, "A PLAYER"); }
			sprintf(str, "%s JOINED %s", name, NetGetSlotTeam(ev->a) == NET_TEAM_BLUE ? "BLUE" : "GREEN");
			ObjMgr.NetLogInfo(str);
			break;
		case NETEV_LEAVE:
			ObjMgr.NetLogInfo("A PLAYER LEFT");
			break;
		case NETEV_TEAMSWITCH:
			if( ev->b == myslot ){
				SetCenterMessage(NetGetSlotTeam(myslot) == NET_TEAM_BLUE ? "AUTO BALANCE: YOU ARE NOW BLUE" : "AUTO BALANCE: YOU ARE NOW GREEN");
			}
			else{
				ObjMgr.NetLogInfo("AUTO BALANCE");
			}
			break;
		case NETEV_MATCHEND:
			if( ev->a == NET_TEAM_BLUE ){ SetCenterMessage("BLUE TEAM WINS"); }
			else if( ev->a == NET_TEAM_GREEN ){ SetCenterMessage("GREEN TEAM WINS"); }
			else{ SetCenterMessage("DRAW"); }
			break;
		case NETEV_MATCHSTART:
			SetCenterMessage("NEW MATCH");
			break;
	}
}

void NetGame::ClientApplySnapshot(NetSnapshot *snap)
{
	//slot can change by auto balance
	if( (snap->yourslot != myslot)&&(snap->yourslot < NET_SLOTS) ){
		myslot = snap->yourslot;
		myteam = NetGetSlotTeam(myslot);
		ObjMgr.SetPlayerID(myslot);
	}
	playermask = snap->playermask;
	matchstate = snap->matchstate;
	matchticks = snap->timeleft;
	score[0] = snap->score[0];
	score[1] = snap->score[1];

	for(int i=0; i<NET_SLOTS; i++){
		ObjMgr.SetNetPlayerFlag(i, (playermask & (1 << i)) != 0);
		ObjMgr.NetApplyHumanState(i, &snap->human[i]);
	}
	for(int i=0; i<snap->shots; i++){
		ObjMgr.NetReplayShot(&snap->shot[i]);
	}

	//reliable events, in order, once each
	for(int pass=0; pass<NET_MAX_EVENTS; pass++){
		bool progressed = false;
		for(int i=0; i<snap->events; i++){
			if( snap->event[i].seq == (unsigned short)(lastevent + 1) ){
				ClientHandleEvent(&snap->event[i]);
				lastevent = snap->event[i].seq;
				progressed = true;
			}
		}
		if( progressed == false ){ break; }
	}
	//events older than what we have are skipped; if the server skipped ahead, follow it
	if( snap->events > 0 ){
		unsigned short first = snap->event[0].seq;
		if( (short)(first - (unsigned short)(lastevent + 1)) > 0 ){ lastevent = (unsigned short)(first - 1); }
	}
}

//! @brief One client logic tick
//! @param io_rx,io_ry local view angles (reset when our soldier respawns or changes slot)
//! @return true when the world was advanced
bool NetGame::ClientTick(float *io_rx, float *io_ry)
{
	if( mode != 2 ){ return false; }

	if( centermsgcnt > 0 ){ centermsgcnt -= 1; }
	for(int i=0; i<NETGAME_FEED; i++){
		if( feed[i].cnt > 0 ){ feed[i].cnt -= 1; }
	}

	if( disconnectcnt > 0 ){
		disconnectcnt += 1;
		return false;
	}
	ClientReceive();
	if( started == false ){ return false; }

	//how many snapshots are waiting
	int buffered = 0;
	unsigned int newest = nexttick;
	for(int i=0; i<NETGAME_SNAPBUF; i++){
		NetSnapshot *s = &snapbuf[i];
		if( s->valid && ((int)(s->tick - nexttick) >= 0) ){
			buffered += 1;
			if( (int)(s->tick - newest) > 0 ){ newest = s->tick; }
		}
	}

	//keep about 2 ticks of delay; catch up when we fall behind
	int steps = 1;
	if( buffered > 4 ){ steps = 2; }
	if( buffered > 8 ){ steps = buffered - 3; }
	if( steps > 6 ){ steps = 6; }

	bool advanced = false;
	for(int n=0; n<steps; n++){
		NetSnapshot *s = &snapbuf[nexttick % NETGAME_SNAPBUF];
		if( (s->valid == false)||(s->tick != nexttick) ){
			//missing: wait a little, then skip to the next one we have
			if( (int)(newest - nexttick) <= 0 ){ break; }
			waitcnt += 1;
			if( waitcnt < 2 ){ break; }
			unsigned int next = newest;
			for(int i=0; i<NETGAME_SNAPBUF; i++){
				NetSnapshot *t = &snapbuf[i];
				if( t->valid && ((int)(t->tick - nexttick) > 0) && ((int)(t->tick - next) < 0) ){ next = t->tick; }
			}
			nexttick = next;
			s = &snapbuf[nexttick % NETGAME_SNAPBUF];
			if( (s->valid == false)||(s->tick != nexttick) ){ break; }
		}
		waitcnt = 0;

		human *me = ObjMgr.GetHumanObject(myslot);
		int oldslot = myslot;
		bool wasdead = (me->GetHP() <= 0);

		ClientApplySnapshot(s);
		s->valid = false;
		tick = nexttick;
		nexttick += 1;

		//our soldier: keep the local view angles (the server's are a round trip old)
		me = ObjMgr.GetHumanObject(myslot);
		if( (oldslot != myslot)||(wasdead && (me->GetHP() > 0)) ){
			me->GetRxRy(io_rx, io_ry);
		}
		if( me->GetHP() > 0 ){
			me->SetRxRy(*io_rx, *io_ry);
		}

		ObjMgr.Process(-1, false, false);
		advanced = true;
	}
	return advanced;
}

//-----------------------------------------------------------------------------
// HUD
//-----------------------------------------------------------------------------

static int TeamColor(D3DGraphics *d3dg, int team, float alpha)
{
	if( team == NET_TEAM_BLUE ){ return d3dg->GetColorCode(0.45f,0.65f,1.0f,alpha); }
	if( team == NET_TEAM_GREEN ){ return d3dg->GetColorCode(0.45f,1.0f,0.45f,alpha); }
	return d3dg->GetColorCode(0.8f,0.8f,0.8f,alpha);
}

static void ShadowText(D3DGraphics *d3dg, int x, int y, const char *str, int color, int w, int h)
{
	d3dg->Draw2DTextureFontText(x+1, y+1, str, d3dg->GetColorCode(0.0f,0.0f,0.0f,0.8f), w, h);
	d3dg->Draw2DTextureFontText(x, y, str, color, w, h);
}

//! @brief Scores, timer, kill feed, messages and the scoreboard (TAB)
void NetGame::RenderHUD(bool showscores)
{
	if( (mode == 0)||(d3dg == NULL) ){ return; }

	UIScaleScope uiscale(d3dg);
	int sw = GameConfig.GetScreenWidth();
	int sh = GameConfig.GetScreenHeight();
	char str[128];

	//score and time
	int secs = matchticks;
	if( mode == 1 ){ secs = matchticks / (int)GAMEFPS; }
	if( secs < 0 ){ secs = 0; }
	sprintf(str, "%d", score[0]);
	ShadowText(d3dg, sw/2 - 60 - (int)strlen(str)*16, 6, str, TeamColor(d3dg, NET_TEAM_BLUE, 1.0f), 16, 20);
	sprintf(str, "%d", score[1]);
	ShadowText(d3dg, sw/2 + 60, 6, str, TeamColor(d3dg, NET_TEAM_GREEN, 1.0f), 16, 20);
	if( matchstate == 0 ){ sprintf(str, "%d:%02d", secs/60, secs%60); }
	else{ strcpy(str, "END"); }
	ShadowText(d3dg, sw/2 - (int)strlen(str)*6, 9, str, d3dg->GetColorCode(1.0f,1.0f,1.0f,1.0f), 12, 16);

	//kill feed
	int y = 34;
	for(int i=0; i<NETGAME_FEED; i++){
		NetFeedLine *f = &feed[i];
		if( f->cnt <= 0 ){ continue; }
		float a = (f->cnt < (int)GAMEFPS) ? (float)f->cnt / GAMEFPS : 1.0f;
		char mid[8];
		strcpy(mid, f->headshot ? " (HS) " : " > ");
		int wk = (f->killer < NET_SLOTS) ? (int)strlen(f->killername) : 0;
		int total = wk + (int)strlen(mid) + (int)strlen(f->victimname);
		int x = sw - 8 - total*8;
		if( f->killer < NET_SLOTS ){
			ShadowText(d3dg, x, y, f->killername, TeamColor(d3dg, f->killerteam, a), 8, 12);
			x += wk*8;
		}
		ShadowText(d3dg, x, y, mid, d3dg->GetColorCode(1.0f,1.0f,1.0f,a), 8, 12);
		x += (int)strlen(mid)*8;
		ShadowText(d3dg, x, y, f->victimname, TeamColor(d3dg, f->victimteam, a), 8, 12);
		y += 14;
	}

	if( mode == 2 ){
		human *me = ObjMgr.GetHumanObject(myslot);

		//team and ping
		sprintf(str, "%s  PING %d", (myteam == NET_TEAM_BLUE) ? "BLUE" : "GREEN", lastping);
		ShadowText(d3dg, 8, 8, str, TeamColor(d3dg, myteam, 1.0f), 8, 12);

		if( me->GetHP() <= 0 ){
			ShadowText(d3dg, sw/2 - 9*8, sh/2 + 40, "RESPAWNING", d3dg->GetColorCode(1.0f,1.0f,1.0f,1.0f), 16, 20);
		}
		else if( me->GetInvincibleFlag() ){
			ShadowText(d3dg, sw/2 - 8*8, sh/2 + 40, "SPAWN PROTECTED", d3dg->GetColorCode(1.0f,1.0f,0.5f,0.8f), 8, 12);
		}

		if( disconnectcnt > 0 ){
			ShadowText(d3dg, sw/2 - (int)strlen(centermsg)*10, sh/2 - 60, centermsg, d3dg->GetColorCode(1.0f,0.3f,0.3f,1.0f), 20, 26);
		}
		else if( centermsgcnt > 0 ){
			float a = (centermsgcnt < (int)GAMEFPS) ? (float)centermsgcnt / GAMEFPS : 1.0f;
			ShadowText(d3dg, sw/2 - (int)strlen(centermsg)*8, sh/2 - 80, centermsg, d3dg->GetColorCode(1.0f,0.85f,0.3f,a), 16, 20);
		}
	}

	if( (showscores == false)&&(matchstate == 0) ){ return; }

	//scoreboard
	int bw = 520, bh = 300;
	int bx = (sw - bw)/2, by = (sh - bh)/2;
	d3dg->Draw2DBox(bx, by, bx+bw, by+bh, d3dg->GetColorCode(0.0f,0.0f,0.0f,0.7f));
	ShadowText(d3dg, bx+12, by+10, "TEAM DEATHMATCH  /  DUEL", d3dg->GetColorCode(1.0f,1.0f,1.0f,1.0f), 12, 16);
	for(int t=0; t<2; t++){
		int team = (t == 0) ? NET_TEAM_BLUE : NET_TEAM_GREEN;
		int cx = bx + 12 + t*(bw/2);
		sprintf(str, "%s  %d", t == 0 ? "BLUE" : "GREEN", score[t]);
		ShadowText(d3dg, cx, by+40, str, TeamColor(d3dg, team, 1.0f), 12, 16);
		ShadowText(d3dg, cx, by+62, "NAME             K   D  PING", d3dg->GetColorCode(0.7f,0.7f,0.7f,1.0f), 8, 12);
		int row = 0;
		for(int i=0; i<NET_SLOTS; i++){
			if( NetGetSlotTeam(i) != team ){ continue; }
			char name[NET_NAME_LEN+1];
			SlotName(i, name);
			if( roster[i].player ){
				sprintf(str, "%-16s %2d %3d %4d", name, roster[i].kills, roster[i].deaths, roster[i].ping);
			}
			else{
				sprintf(str, "%-16s %2d %3d  BOT", name, roster[i].kills, roster[i].deaths);
			}
			int color = TeamColor(d3dg, team, roster[i].player ? 1.0f : 0.6f);
			if( (mode == 2)&&(i == myslot) ){ color = d3dg->GetColorCode(1.0f,1.0f,0.4f,1.0f); }
			ShadowText(d3dg, cx, by+80 + row*18, str, color, 8, 12);
			row += 1;
		}
	}
	ShadowText(d3dg, bx+12, by+bh-44, "FREE SERVER RUN IN GOOD FAITH. IT MAY STOP AT ANY TIME.", d3dg->GetColorCode(1.0f,0.8f,0.4f,1.0f), 8, 12);
	sprintf(str, "FIRST TO %d KILLS  /  AUTO TEAM BALANCE ON", (mode == 1) ? scorelimit : 50);
	ShadowText(d3dg, bx+12, by+bh-24, str, d3dg->GetColorCode(0.7f,0.7f,0.7f,1.0f), 8, 12);
}

//! @brief Server window: status text
void NetGame::RenderServerInfo()
{
	if( (mode != 1)||(d3dg == NULL) ){ return; }
	UIScaleScope uiscale(d3dg);
	char str[160];
	int players = 0;
	for(int i=0; i<NET_SLOTS; i++){ if( peers[i].used ){ players += 1; } }
	sprintf(str, "XOPSHD SERVER  UDP %d  PLAYERS %d/%d  TICK %u", port, players, NET_SLOTS, tick);
	ShadowText(d3dg, 8, 40, str, d3dg->GetColorCode(1.0f,1.0f,0.4f,1.0f), 8, 12);
	int y = 56;
	for(int i=0; i<NET_SLOTS; i++){
		if( peers[i].used == false ){ continue; }
		unsigned char *ip = (unsigned char*)&peers[i].addr.ip;
		char pname[NET_NAME_LEN+1];
		SlotName(peers[i].slot, pname);
		sprintf(str, "%-16s SLOT %2d  %d.%d.%d.%d  PING %d", pname, peers[i].slot+1, ip[0], ip[1], ip[2], ip[3], peers[i].ping);
		ShadowText(d3dg, 8, y, str, TeamColor(d3dg, NetGetSlotTeam(peers[i].slot), 1.0f), 8, 12);
		y += 14;
	}
	ShadowText(d3dg, 8, GameConfig.GetScreenHeight() - 20, "LEFT/RIGHT: SPECTATE   TAB: SCORES   CLOSE WINDOW TO STOP", d3dg->GetColorCode(0.7f,0.7f,0.7f,1.0f), 8, 12);
}
