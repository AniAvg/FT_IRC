#include "CommandHandler.hpp"
#include "Server.hpp"

#include <cctype>
#include <iostream>
#include <vector>

void CommandHandler::handleMessage(Server& server, int fd,
	const std::string& message)
{
	std::string command;
	std::vector<std::string> params;
	std::string::size_type pos = 0;

	while (pos < message.size() && message[pos] == ' ')
		++pos;

	std::string::size_type start = pos;
	while (pos < message.size() && message[pos] != ' ')
		++pos;

	command = message.substr(start, pos - start);
	for (std::size_t i = 0; i < command.size(); ++i)
		command[i] = static_cast<char>(std::toupper(
			static_cast<unsigned char>(command[i])));

	while (pos < message.size())
	{
		while (pos < message.size() && message[pos] == ' ')
			++pos;
		if (pos >= message.size())
			break ;

		if (message[pos] == ':')
		{
			params.push_back(message.substr(pos + 1));
			break ;
		}

		start = pos;
		while (pos < message.size() && message[pos] != ' ')
			++pos;
		params.push_back(message.substr(start, pos - start));
	}

	if (command == "PASS")
		server.handlePass(fd, params);
	else if (command == "NICK")
		server.handleNick(fd, params);
	else if (command == "USER")
		server.handleUser(fd, params);
	else if (command == "JOIN")
		server.handleJoin(fd, params);
	else if (command == "PRIVMSG")
		server.handlePrivmsg(fd, params);
	else if (command == "KICK")
		server.handleKick(fd, params);
	else if (command == "INVITE")
		server.handleInvite(fd, params);
	else if (command == "TOPIC")
		server.handleTopic(fd, params);
	else if (command == "MODE")
		server.handleMode(fd, params);
	else if (command == "PART")
		server.handlePart(fd, params);
	else if (command == "PING")
		server.handlePing(fd, params);
	else if (command == "QUIT")
		server.handleQuit(fd, params);
	else
		std::cout << "Unknown or not implemented command: " << command << std::endl;

	for (std::size_t i = 0; i < params.size(); ++i)
		std::cout << "Parameter " << i + 1 << ": " << params[i] << std::endl;
}
