#include "CommandHandler.hpp"
#include "Server.hpp"

#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <map>
#include <set>
#include <iostream>
#include <vector>

void CommandHandler::handleMessage(Server& server, int fd, const std::string& message)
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
		CommandHandler::handlePass(server, fd, params);
	else if (command == "NICK")
		CommandHandler::handleNick(server, fd, params);
	else if (command == "USER")
		CommandHandler::handleUser(server, fd, params);
	else if (command == "JOIN")
		CommandHandler::handleJoin(server, fd, params);
	else if (command == "PRIVMSG")
		CommandHandler::handlePrivmsg(server, fd, params);
	else if (command == "KICK")
		CommandHandler::handleKick(server, fd, params);
	else if (command == "INVITE")
		CommandHandler::handleInvite(server, fd, params);
	else if (command == "TOPIC")
		CommandHandler::handleTopic(server, fd, params);
	else if (command == "MODE")
		CommandHandler::handleMode(server, fd, params);
	else if (command == "PART")
		CommandHandler::handlePart(server, fd, params);
	else if (command == "PING")
		server.handlePing(fd, params);
	else if (command == "CAP")
		server.handleCap(fd, params);
	else if (command == "QUIT")
		CommandHandler::handleQuit(server, fd, params);
	else
		std::cout << "Unknown or not implemented command: " << command << std::endl;

	for (std::size_t i = 0; i < params.size(); ++i)
		std::cout << "Parameter " << i + 1 << ": " << params[i] << std::endl;
}

void CommandHandler::handlePass(Server& server, int fd, const std::vector<std::string>& params)
{
	std::map<int, Client>::iterator it = server.clients.find(fd);
	if (it == server.clients.end())
		return ;

	if (params.size() != 1)
	{
		server.queueMessage(fd, ":ircserv 461 * PASS :Not enough parameters\r\n");
		std::cout << "PASS: missing or invalid parameter count" << std::endl;
		return ;
	}

	if (it->second.isRegistered())
	{
		server.queueMessage(fd, ":ircserv 462 " + it->second.getNickname()
			+ " :You may not reregister\r\n");
		std::cout << "PASS: client is already authenticated" << std::endl;
		return ;
	}

	if (params[0] == server.password)
	{
		it->second.setPasswordAuthenticated(true);
		std::cout << "FD " << fd << " authenticated successfully" << std::endl;
	}
	else
	{
		server.queueMessage(fd, ":ircserv 464 * :Password incorrect\r\n");

		std::cout << "FD " << fd << " provided an incorrect server.password" << std::endl;
	}
}


/// dup nickname checking
static bool equalsIgnoreCase(const std::string& a, const std::string& b)
{
	if (a.size() != b.size())
		return false;

	for (std::size_t i = 0; i < a.size(); ++i)
	{
		unsigned char ca = static_cast<unsigned char>(a[i]);
		unsigned char cb = static_cast<unsigned char>(b[i]);

		if (std::tolower(ca) != std::tolower(cb))
			return false;
	}

	return true;
}




void CommandHandler::handleNick(Server& server, int fd, const std::vector<std::string>& params)
{
	std::map<int, Client>::iterator clientIt = server.clients.find(fd);
	if (clientIt == server.clients.end())
		return ;

	if (params.size() != 1 || params[0].empty())
	{
		server.queueMessage(fd, ":ircserv 431 * :No nickname given\r\n");
		std::cout << "NICK: missing or invalid parameter" << std::endl;
		return ;
	}

	const std::string& nickname = params[0];
	if (nickname.size() > 9 || !std::isalpha(static_cast<unsigned char>(nickname[0])))
	{
		server.queueMessage(fd, ":ircserv 432 * " + nickname + " :Erroneous nickname\r\n");
		std::cout << "NICK: invalid nickname" << std::endl;
		return ;
	}

	for (std::size_t i = 0; i < nickname.size(); ++i)
	{
		unsigned char c = static_cast<unsigned char>(nickname[i]);

		if (!std::isalnum(c) && c != '-' && c != '_')
		{
			server.queueMessage(fd, ":ircserv 432 * " + nickname + " :Erroneous nickname\r\n");
			std::cout << "NICK: invalid nickname" << std::endl;
			return ;
		}
	}
	for (std::map<int, Client>::iterator it = server.clients.begin();
		it != server.clients.end(); ++it)
	{
		if (it->first != fd && !it->second.getNickname().empty()
			&& equalsIgnoreCase(it->second.getNickname(), nickname))
		{
			server.queueMessage(fd, ":ircserv 433 * " + nickname + " :Nickname is already in use\r\n");
			std::cout << "NICK: nickname is already in use" << std::endl;
			return ;
		}
	}

	clientIt->second.setNickname(nickname);
	server.checkRegistration(fd);

	std::cout << "FD " << fd << " changed nickname to " << nickname << std::endl;
}

void CommandHandler::handleUser(Server& server, int fd, const std::vector<std::string>& params)
{
	std::map<int, Client>::iterator it = server.clients.find(fd);
	if (it == server.clients.end())
		return ;

	if (params.size() != 4)
	{
		server.queueMessage(fd, ":ircserv 461 * USER :Not enough parameters\r\n");
		std::cout << "USER: invalid parameter count" << std::endl;
		return ;
	}
	if (it->second.isRegistered())
	{
		std::cout << "USER: client is already registered" << std::endl;
		return ;
	}
	if (params[0].empty())
	{
		server.queueMessage(fd, ":ircserv 461 * USER :Not enough parameters\r\n");
		std::cout << "USER: username cannot be empty" << std::endl;
		return ;
	}

	it->second.setUsername(params[0]);
	server.checkRegistration(fd);

	std::cout << "FD " << fd << " set username to " << params[0] << std::endl;

	if (it->second.isRegistered())
		std::cout << "FD " << fd << " is now fully registered!" << std::endl;
}


void CommandHandler::handleJoin(Server& server, int fd, const std::vector<std::string>& params)
{
	std::map<int, Client>::iterator clientIt = server.clients.find(fd);

	if (clientIt == server.clients.end())
		return ;

	if (!clientIt->second.isRegistered())
	{
		server.queueMessage(fd, ":ircserv 451 * :You have not registered\r\n");
		return ;
	}

	// Check parameters
	if (params.empty())
	{
		server.queueMessage(fd, ":ircserv 461 " + clientIt->second.getNickname()
			+ " JOIN :Not enough parameters\r\n");
		return ;
	}

	// Get channel name
	std::string channelName = params[0];

	// Validate channel name
	if (!server.isValidChannelName(channelName))
	{
		server.queueMessage(fd, ":ircserv 403 " + channelName + " :No such channel\r\n");
		return ;
	}

	// Find or create channel
	std::map<std::string, Channel>::iterator channelIt = server.channels.find(channelName);

	if (channelIt == server.channels.end())
	{
		Channel newChannel(channelName);
		server.channels.insert(std::make_pair(channelName, newChannel));

		channelIt = server.channels.find(channelName);
	}

	if (channelIt->second.isInviteOnly() && !channelIt->second.isInvited(fd)
		&& !channelIt->second.getMembers().empty())
	{
		server.queueMessage(fd, ":ircserv 473 " + clientIt->second.getNickname() + " "
			+ channelName + " :Cannot join channel (+i)\r\n");
		return ;
	}
	if (!channelIt->second.getKey().empty()
		&& (params.size() < 2 || params[1] != channelIt->second.getKey()))
	{
		server.queueMessage(fd, ":ircserv 475 " + clientIt->second.getNickname() + " "
			+ channelName + " :Cannot join channel (+k)\r\n");
		return ;
	}
	if (channelIt->second.getUserLimit() > 0
		&& static_cast<int>(channelIt->second.getMembers().size())
		>= channelIt->second.getUserLimit())
	{
		server.queueMessage(fd, ":ircserv 471 " + clientIt->second.getNickname() + " "
			+ channelName + " :Cannot join channel (+l)\r\n");
		return ;
	}

	// Check if client is already a member
	const std::set<int>& members = channelIt->second.getMembers();

	if (members.find(fd) != members.end())
	{
		server.queueMessage(fd, ":ircserv 443 " + clientIt->second.getNickname()
			+ " " + channelName + " :is already on channel\r\n");
		return ;
	}

	// add client to channel
	channelIt->second.addMember(fd);
	if (channelIt->second.getMembers().size() == 1)
		channelIt->second.addOperator(fd);
	channelIt->second.removeInvite(fd);

	// send JOIN confirmation
	std::string message = ":" + clientIt->second.getNickname() + "!"
		+ clientIt->second.getUsername() + "@localhost JOIN " + channelName + "\r\n";

	const std::set<int>& channelMembers = channelIt->second.getMembers();

	for (std::set<int>::const_iterator it = channelMembers.begin();
		it != channelMembers.end(); ++it)
	{
		server.queueMessage(*it, message);
	}

	std::cout << clientIt->second.getNickname() << " joined "
		<< channelName << std::endl;
}




void CommandHandler::handlePrivmsg(Server& server, int fd, const std::vector<std::string>& params)
{
	std::map<int, Client>::iterator sender = server.clients.find(fd);
	if (sender == server.clients.end() || params.size() < 2)
	{
		server.queueMessage(fd, ":ircserv 461 * PRIVMSG :Not enough parameters\r\n");
		return ;
	}
	std::string prefix = ":" + sender->second.getNickname() + "!" + sender->second.getUsername()
		+ "@localhost PRIVMSG " + params[0] + " :" + params[1] + "\r\n";
	if (params[0][0] == '#')
	{
		Channel* channel;
		if (!server.getChannel(params[0], channel) || !channel->hasMember(fd))
		{
			server.queueMessage(fd, ":ircserv 442 " + sender->second.getNickname()
				+ " " + params[0] + " :You're not on that channel\r\n");
			return ;
		}
		server.sendToChannel(*channel, fd, prefix);
		return ;
	}
	for (std::map<int, Client>::iterator it = server.clients.begin(); it != server.clients.end(); ++it)
	{
		if (equalsIgnoreCase(it->second.getNickname(), params[0]))
		{
			server.queueMessage(it->first, prefix);
			return ;
		}
	}
	server.queueMessage(fd, ":ircserv 401 " + params[0] + " :No such nick\r\n");
}

void CommandHandler::handleKick(Server& server, int fd, const std::vector<std::string>& params)
{
	std::map<int, Client>::iterator actor = server.clients.find(fd);
	if (actor == server.clients.end())
		return ;

	const std::string nick = actor->second.getNickname();
	if (params.size() < 2)
	{
		server.queueMessage(fd, ":ircserv 461 " + nick + " KICK :Not enough parameters\r\n");
		return ;
	}

	Channel* channel;
	if (!server.getChannel(params[0], channel))
	{
		server.queueMessage(fd, ":ircserv 403 " + nick + " " + params[0]
			+ " :No such channel\r\n");
		return ;
	}

	if (!channel->hasMember(fd))
	{
		server.queueMessage(fd, ":ircserv 442 " + nick + " " + params[0]
			+ " :You're not on that channel\r\n");
		return ;
	}

	if (!channel->isOperator(fd))
	{
		server.queueMessage(fd, ":ircserv 482 " + params[0] + " :You're not channel operator\r\n");
		return ;
	}

	int targetFd = -1;
	for (std::map<int, Client>::iterator it = server.clients.begin(); it != server.clients.end(); ++it)
	{
		if (equalsIgnoreCase(it->second.getNickname(), params[1]))
		{
			targetFd = it->first;
			break ;
		}
	}

	if (targetFd == -1)
	{
		server.queueMessage(fd, ":ircserv 401 " + nick + " "
			+ params[1] + " :No such nick\r\n");
		return ;
	}

	if (!channel->hasMember(targetFd))
	{
		server.queueMessage(fd, ":ircserv 441 " + nick + " "
			+ params[1] + " " + params[0] + " :They aren't on that channel\r\n");
		return ;
	}

	std::string reason = params.size() > 2 ? params[2] : params[1];

	std::string message = ":" + nick + "!" + actor->second.getUsername()
		+ "@localhost KICK " + params[0] + " " + params[1] + " :" + reason + "\r\n";

	server.sendToChannel(*channel, -1, message);
	channel->removeMember(targetFd);
}

void CommandHandler::handleInvite(Server& server, int fd, const std::vector<std::string>& params)
{
	std::map<int, Client>::iterator actor = server.clients.find(fd);
	if (actor == server.clients.end())
		return ;

	const std::string nick = actor->second.getNickname();

	if (params.size() < 2)
	{
		server.queueMessage(fd, ":ircserv 461 " + nick + " INVITE :Not enough parameters\r\n");
		return ;
	}

	int targetFd = -1;
	for (std::map<int, Client>::iterator it = server.clients.begin();
			it != server.clients.end(); ++it)
	{
		if (equalsIgnoreCase(it->second.getNickname(), params[0]))
		{
			targetFd = it->first;
			break ;
		}
	}

	if (targetFd == -1)
	{
		server.queueMessage(fd, ":ircserv 401 " + nick + " " + params[0] + " :No such nick\r\n");
		return ;
	}

	Channel* channel;
	if (!server.getChannel(params[1], channel))
	{
		server.queueMessage(fd, ":ircserv 403 " + nick + " " + params[1]
			+ " :No such channel\r\n");
		return ;
	}

	if (!channel->hasMember(fd))
	{
		server.queueMessage(fd, ":ircserv 442 " + nick + " "
			+ params[1] + " :You're not on that channel\r\n");
		return ;
	}

	if (channel->hasMember(targetFd))
	{
		server.queueMessage(fd, ":ircserv 443 " + nick + " "
			+ params[0] + " " + params[1] + " :is already on channel\r\n");
		return ;
	}

	if (channel->isInviteOnly() && !channel->isOperator(fd))
	{
		server.queueMessage(fd, ":ircserv 482 " + nick + " "
			+ params[1] + " :You're not channel operator\r\n");
		return ;
	}

	channel->addInvite(targetFd);

	server.queueMessage(fd, ":ircserv 341 " + nick + " " + params[0]
		+ " " + params[1] + "\r\n");

	server.queueMessage(targetFd, ":" + nick + "!" + actor->second.getUsername()
		+ "@localhost INVITE " + params[0] + " " + params[1] + "\r\n");
}



void CommandHandler::handleTopic(Server& server, int fd, const std::vector<std::string>& params)
{
	std::map<int, Client>::iterator actor = server.clients.find(fd);
	if (actor == server.clients.end())
		return ;

	const std::string nick = actor->second.getNickname();

	if (params.empty())
	{
		server.queueMessage(fd, ":ircserv 461 " + nick + " TOPIC :Not enough parameters\r\n");
		return ;
	}

	Channel* channel;
	if (!server.getChannel(params[0], channel))
	{
		server.queueMessage(fd, ":ircserv 403 " + nick + " " + params[0]
			+ " :No such channel\r\n");
		return ;
	}

	if (!channel->hasMember(fd))
	{
		server.queueMessage(fd, ":ircserv 442 " + nick + " " + params[0]
			+ " :You're not on that channel\r\n");
		return ;
	}

	if (params.size() == 1)
	{
		if (channel->getTopic().empty())
			server.queueMessage(fd, ":ircserv 331 " + nick + " " + params[0] + " :No topic is set\r\n");
		else
			server.queueMessage(fd, ":ircserv 332 " + nick + " " + params[0] + " :" + channel->getTopic() + "\r\n");
		return ;
	}

	if (channel->isTopicOperatorsOnly() && !channel->isOperator(fd))
	{
		server.queueMessage(fd, ":ircserv 482 " + nick + " "
			+ params[0] + " :You're not channel operator\r\n");
		return ;
	}

	channel->setTopic(params[1]);

	std::string message = ":" + nick + "!" + actor->second.getUsername()
		+ "@localhost TOPIC " + params[0] + " :" + params[1] + "\r\n";

	server.sendToChannel(*channel, -1, message);
}




void CommandHandler::handleMode(Server& server, int fd,
	const std::vector<std::string>& params)
{
	std::map<int, Client>::iterator actor = server.clients.find(fd);
	if (actor == server.clients.end())
		return ;

	const std::string nick = actor->second.getNickname();
	if (params.empty())
	{
		server.queueMessage(fd, ":ircserv 461 " + nick + " MODE :Not enough parameters\r\n");
		return ;
	}

	Channel* channel;
	if (!server.getChannel(params[0], channel))
	{
		server.queueMessage(fd, ":ircserv 403 " + nick + " "
			+ params[0] + " :No such channel\r\n");
		return ;
	}

	if (params.size() == 1)
	{
		std::string modes = "+";
		std::string arguments;

		if (channel->isInviteOnly())
			modes += "i";
		if (channel->isTopicOperatorsOnly())
			modes += "t";
		if (!channel->getKey().empty())
		{
			modes += "k";
			arguments += " " + channel->getKey();
		}
		if (channel->getUserLimit() > 0)
		{
			modes += "l";

			std::ostringstream limit;
			limit << channel->getUserLimit();
			arguments += " " + limit.str();
		}

		server.queueMessage(fd, ":ircserv 324 " + nick + " "
			+ params[0] + " " + modes + arguments + "\r\n");
		return ;
	}

	if (!channel->isOperator(fd))
	{
		server.queueMessage(fd, ":ircserv 482 " + nick + " "
			+ params[0] + " :You're not channel operator\r\n");
		return ;
	}

	bool adding = true;
	std::size_t argument = 2;
	std::string modeChanges;
	std::string modeArguments;
	char lastSign = '\0';

	for (std::size_t i = 0; i < params[1].size(); ++i)
	{
		char mode = params[1][i];

		if (mode == '+')
		{
			adding = true;
			continue;
		}
		if (mode == '-')
		{
			adding = false;
			continue;
		}

		if (mode != 'i' && mode != 't' && mode != 'k'
			&& mode != 'l' && mode != 'o')
		{
			server.queueMessage(fd, ":ircserv 472 " + nick + " "
				+ std::string(1, mode) + " :is unknown mode char to me\r\n");
			continue;
		}

		bool changed = false;
		std::string modeArgument;

		if (mode == 'i')
		{
			if (channel->isInviteOnly() != adding)
			{
				channel->setInviteOnly(adding);
				changed = true;
			}
		}
		else if (mode == 't')
		{
			if (channel->isTopicOperatorsOnly() != adding)
			{
				channel->setTopicOperatorsOnly(adding);
				changed = true;
			}
		}
		else if (mode == 'k')
		{
			if (adding)
			{
				if (argument >= params.size())
				{
					server.queueMessage(fd, ":ircserv 461 " + nick
						+ " MODE :Not enough parameters\r\n");
					continue;
				}

				modeArgument = params[argument++];

				if (channel->getKey() != modeArgument)
				{
					channel->setKey(modeArgument);
					changed = true;
				}
			}
			else if (!channel->getKey().empty())
			{
				channel->removeKey();
				changed = true;
			}
		}
		else if (mode == 'l')
		{
			if (adding)
			{
				if (argument >= params.size())
				{
					server.queueMessage(fd, ":ircserv 461 " + nick
						+ " MODE :Not enough parameters\r\n");
					continue;
				}

				modeArgument = params[argument++];

				char* end = NULL;
				errno = 0;
				long limit = std::strtol(modeArgument.c_str(), &end, 10);

				if (modeArgument.empty() || *end != '\0' || errno == ERANGE
						|| limit < 1 || limit > 2147483647L)
					continue;

				if (channel->getUserLimit() != static_cast<int>(limit))
				{
					channel->setUserLimit(static_cast<int>(limit));
					changed = true;
				}
			}
			else if (channel->getUserLimit() != 0)
			{
				channel->setUserLimit(0);
				changed = true;
			}
		}
		else if (mode == 'o')
		{
			if (argument >= params.size())
			{
				server.queueMessage(fd, ":ircserv 461 " + nick
					+ " MODE :Not enough parameters\r\n");
				continue;
			}

			modeArgument = params[argument++];

			int targetFd = -1;

			for (std::map<int, Client>::iterator it = server.clients.begin();
					it != server.clients.end(); ++it)
			{
				if (equalsIgnoreCase(it->second.getNickname(), modeArgument))
				{
					targetFd = it->first;
					break;
				}
			}

			if (targetFd == -1)
			{
				server.queueMessage(fd, ":ircserv 401 " + nick
					+ " " + modeArgument + " :No such nick\r\n");
				continue;
			}

			if (!channel->hasMember(targetFd))
			{
				server.queueMessage(fd, ":ircserv 441 " + nick
					+ " " + modeArgument + " " + params[0]
					+ " :They aren't on that channel\r\n");
				continue;
			}

			if (channel->isOperator(targetFd) == adding)
				continue;

			if (adding)
				channel->addOperator(targetFd);
			else
				channel->removeOperator(targetFd);

			changed = true;
		}

		if (changed)
		{
			char sign = adding ? '+' : '-';

			if (lastSign != sign)
			{
				modeChanges += sign;
				lastSign = sign;
			}

			modeChanges += mode;

			if ((mode == 'k' && adding) || (mode == 'l' && adding)
				|| mode == 'o')
			{
				if (!modeArguments.empty())
					modeArguments += " ";

				modeArguments += modeArgument;
			}
		}
	}

	if (!modeChanges.empty())
	{
		std::string message = ":" + nick + "!" + actor->second.getUsername()
			+ "@localhost MODE " + params[0] + " " + modeChanges;

		if (!modeArguments.empty())
			message += " " + modeArguments;

		message += "\r\n";

		server.sendToChannel(*channel, -1, message);
	}
}



void CommandHandler::handlePart(Server& server, int fd,
	const std::vector<std::string>& params)
{
	std::map<int, Client>::iterator actor = server.clients.find(fd);
	if (actor == server.clients.end())
		return ;

	const std::string nick = actor->second.getNickname();

	if (params.empty())
	{
		server.queueMessage(fd, ":ircserv 461 " + nick
			+ " PART :Not enough parameters\r\n");
		return ;
	}

	Channel* channel;
	if (!server.getChannel(params[0], channel))
	{
		server.queueMessage(fd, ":ircserv 403 " + nick + " "
			+ params[0] + " :No such channel\r\n");
		return ;
	}

	if (!channel->hasMember(fd))
	{
		server.queueMessage(fd, ":ircserv 442 " + nick + " "
			+ params[0] + " :You're not on that channel\r\n");
		return ;
	}

	std::string message = ":" + nick + "!"
		+ actor->second.getUsername() + "@localhost PART " + params[0];

	if (params.size() > 1)
		message += " :" + params[1];

	message += "\r\n";

	server.sendToChannel(*channel, -1, message);

	channel->removeMember(fd);

	if (channel->getMembers().empty())
		server.channels.erase(params[0]);
}




void CommandHandler::handleQuit(Server& server, int fd,
	const std::vector<std::string>& params)
{
	std::map<int, Client>::iterator actor = server.clients.find(fd);
	if (actor == server.clients.end())
		return;

	std::string message = ":" + actor->second.getNickname()
		+ "!" + actor->second.getUsername()
		+ "@localhost QUIT";

	if (!params.empty())
		message += " :" + params[0];
	else
		message += " :Client Quit";

	message += "\r\n";

	std::set<int> recipients;

	for (std::map<std::string, Channel>::iterator it =
			server.channels.begin(); it != server.channels.end(); ++it)
	{
		if (it->second.hasMember(fd))
		{
			const std::set<int>& members = it->second.getMembers();

			for (std::set<int>::const_iterator member = members.begin();
					member != members.end(); ++member)
			{
				if (*member != fd)
					recipients.insert(*member);
			}
		}
	}

	for (std::set<int>::const_iterator it = recipients.begin();
			it != recipients.end(); ++it)
	{
		server.queueMessage(*it, message);
	}

	server.disconnectClient(fd);
}

