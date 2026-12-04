#pragma once

#include <string>

class Server;

class CommandHandler
{
public:
	static void handleMessage(Server& server, int fd, const std::string& message);
};
