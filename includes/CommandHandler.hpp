#pragma once

#include <string>
#include <vector>
#include <sstream>
#include <set>
#include <cstdlib>
#include <cerrno>
#include <climits>

class Server;

class CommandHandler
{
public:
	static void handleMessage(Server& server, int fd, const std::string& message);
	static void handlePass(Server& server, int fd, const std::vector<std::string>& params);
	static void handleNick(Server& server, int fd, const std::vector<std::string>& params);
	static void handleJoin(Server& server, int fd, const std::vector<std::string>& params);
	static void handleUser(Server& server, int fd, const std::vector<std::string>& params);
	static void handlePrivmsg(Server& server, int fd, const std::vector<std::string>& params);
	static void handleKick(Server& server, int fd, const std::vector<std::string>& params);
	static void handleInvite(Server& server, int fd, const std::vector<std::string>& params);
	static void handleTopic(Server& server, int fd, const std::vector<std::string>& params);
	static void handleMode(Server& server, int fd, const std::vector<std::string>& params);
	static void handlePart(Server& server, int fd, const std::vector<std::string>& params);
	static void handleQuit(Server& server, int fd, const std::vector<std::string>& params);
};
