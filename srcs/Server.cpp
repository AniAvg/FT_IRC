#include "Server.hpp"

Server::Server(int port, const std::string& password) : listeningFd(-1), port(port), password(password)
{}

Server::~Server()
{
	if (listeningFd != -1)
		close(listeningFd);
}


void Server::init()
{
	//create socket
	listeningFd = socket(AF_INET, SOCK_STREAM, 0);
	if (listeningFd == -1)
		throw std::runtime_error(std::string("socket: ") + std::strerror(errno));

	if (signal(SIGPIPE, SIG_IGN) == SIG_ERR)
		throw std::runtime_error("Signal: failed to ignore SIGPIPE");

	// configure socket
	int yes = 1;
	if (setsockopt(listeningFd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes)) == -1)
	{
		int error = errno;
		close(listeningFd);
		listeningFd = -1;
		throw std::runtime_error(std::string("setsockopt: ") + std::strerror(error));
	}

	//make socket non blocking
	if (fcntl(listeningFd, F_SETFL, O_NONBLOCK) == -1)
	{
		int error = errno;
		close(listeningFd);
		listeningFd = -1;
		throw std::runtime_error(std::string("fcntl: ") + std::strerror(error));
	}

	//prepare the address
	sockaddr_in address;
	std::memset(&address, 0, sizeof(address));

	address.sin_family = AF_INET;
	address.sin_addr.s_addr = htonl(INADDR_ANY);
	address.sin_port = htons(static_cast<unsigned short>(port));

	//bind the socket to the port
	if (bind(listeningFd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) == -1)
	{
		int error = errno;
		close(listeningFd);
		listeningFd = -1;
		throw std::runtime_error(std::string("bind: ") + std::strerror(error));
	}

	//start listening
	if (listen(listeningFd, SOMAXCONN) == -1)
	{
		int error = errno;
		close(listeningFd);
		listeningFd = -1;
		throw std::runtime_error(std::string("listen: ") + std::strerror(error));
	}

	std::cout << "Server is listening on port " << port << std::endl;
}



// getter functions
int Server::getListeningFd() const
{
	return listeningFd;
}

int Server::getPort() const
{
	return port;
}

// setter
void Server::setListeningFd(int fd)
{
	this->listeningFd = fd;
}


void Server::run()
{
	bool serverRegistered = false;
	for (std::size_t i = 0; i < pollFds.size(); i++)
	{
		if (pollFds[i].fd == listeningFd)
		{
			serverRegistered = true;
			break ;
		}
	}

	if (!serverRegistered)
	{
		struct pollfd serverPoll;

		serverPoll.fd = listeningFd;
		serverPoll.events = POLLIN;
		serverPoll.revents = 0;

		pollFds.push_back(serverPoll);
	}

	while (true)
	{
		int result = poll(&pollFds[0], pollFds.size(), -1);

		if (result == -1)
		{
			if (errno == EINTR)
				continue ;

			throw std::runtime_error(std::string("poll: ") + std::strerror(errno));
		}

		for (std::size_t i = pollFds.size(); i > 0; --i)
		{
			int fd = pollFds[i - 1].fd;
			short events = pollFds[i - 1].revents;

			if (events == 0)
				continue ;

			if (fd == listeningFd)
			{
				if (events & (POLLERR | POLLHUP | POLLNVAL))
					throw std::runtime_error("poll: listening socket error");
				if (events & POLLIN)
					acceptClient();
				continue ;
			}

			if (events & POLLIN)
				handleClient(fd);
			if (events & POLLOUT)
				sendMessage(fd);
			if (events & (POLLHUP | POLLERR | POLLNVAL))
				disconnectClient(fd);
		}
	}
}


void Server::acceptClient()
{
	int clientFd = accept(listeningFd, NULL, NULL);
	if (clientFd == -1)
	{
		std::cerr << "accept failed" << std::endl;
		return ;
	}

	if (fcntl(clientFd, F_SETFL, O_NONBLOCK) == -1)
	{
		int error = errno;
		close(clientFd);
		throw std::runtime_error(std::string("fcntl client: ") + std::strerror(error));
	}

	clients.insert(std::make_pair(clientFd, Client()));

	struct pollfd clientPoll;

	clientPoll.fd = clientFd;
	clientPoll.events = POLLIN;
	clientPoll.revents = 0;

	pollFds.push_back(clientPoll);

	std::cout << "New client connected. FD: " << clientFd << std::endl;

}



void Server::checkRegistration(int fd)
{
	std::map<int, Client>::iterator it = clients.find(fd);

	if (it == clients.end())
		return ;

	if (it->second.isRegistered() &&
		!it->second.isRegistrationCompleted())
	{
		std::string nickname = it->second.getNickname();

		queueMessage(fd, ":ircserv 001 " + nickname + " :Welcome to the IRC server\r\n");

		it->second.setRegistrationCompleted(true);

		std::cout << "FD " << fd << " is now fully registered!" << std::endl;
	}
}



void Server::handleClient(int fd)
{
	char buffer[512];

	// read the bytes currently available from this clinent
	ssize_t bytesReceived = recv(fd, buffer, sizeof(buffer), 0);

	if (bytesReceived > 0)
	{
		std::map<int, Client>::iterator it = clients.find(fd);
		if (it == clients.end())
			return ;

		it->second.appendToInputBuffer(std::string(buffer, static_cast<std::size_t>(bytesReceived)));

		// std::string& input= const_cast<std::string &>(it->second.getInputBuffer());

		std::string message;
		while (it->second.extractMessage(message))
		{
			handleMessage(fd, message);
			if (clients.find(fd) == clients.end())
				return ;
		}
	}
	else if (bytesReceived == 0)
	{
		disconnectClient(fd);
	}
	else
	{
		std::cerr << "recv failed on FD " << fd << std::endl;
	}
}

void Server::disconnectClient(int fd)
{
	std::map<int, Client>::iterator clientIt = clients.find(fd);

	if (clientIt == clients.end())
		return ;

	for (std::map<std::string, Channel>::iterator channelIt = channels.begin();
		channelIt != channels.end(); )
	{
		channelIt->second.removeMember(fd);
		if (channelIt->second.getMembers().empty())
		{
			std::map<std::string, Channel>::iterator emptyChannel = channelIt++;
			channels.erase(emptyChannel);
		}
		else
			++channelIt;
	}

	close(fd);
	clients.erase(clientIt);

	for (std::vector<struct pollfd>::iterator it = pollFds.begin(); it != pollFds.end(); ++it)
	{
		if (it->fd == fd)
		{
			pollFds.erase(it);
			break ;
		}
	}

	std::cout << "Client disconnected. FD: " << fd << std::endl;
}

bool Server::isValidChannelName(const std::string& name) const
{
	return !name.empty() && name[0] == '#' && name.size() > 1
		&& name.find_first_of(" ,\007") == std::string::npos;
}

bool Server::getChannel(const std::string& name, Channel*& channel)
{
	std::map<std::string, Channel>::iterator it = channels.find(name);
	if (it == channels.end())
	{
		channel = NULL;
		return false;
	}
	channel = &it->second;
	return true;
}

void Server::sendToChannel(const Channel& channel, int excludedFd,
	const std::string& message)
{
	const std::set<int>& members = channel.getMembers();
	for (std::set<int>::const_iterator it = members.begin();
		it != members.end(); ++it)
	{
		if (*it != excludedFd)
			queueMessage(*it, message);
	}
}





void Server::handlePass(int fd, const std::vector<std::string>& params)
{
	std::map<int, Client>::iterator it = clients.find(fd);
	if (it == clients.end())
		return ;

	if (params.size() != 1)
	{
		queueMessage(fd, ":ircserv 461 * PASS :Not enough parameters\r\n");
		std::cout << "PASS: missing or invalid parameter count" << std::endl;
		return ;
	}

	if (it->second.isRegistered())
	{
		queueMessage(fd, ":ircserv 462 " + it->second.getNickname()
			+ " :You may not reregister\r\n");
		std::cout << "PASS: client is already authenticated" << std::endl;
		return ;
	}

	if (params[0] == password)
	{
		it->second.setPasswordAuthenticated(true);
		std::cout << "FD " << fd << " authenticated successfully" << std::endl;
	}
	else
	{
		queueMessage(fd, ":ircserv 464 * :Password incorrect\r\n");

		std::cout << "FD " << fd << " provided an incorrect password" << std::endl;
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




void Server::handleNick(int fd, const std::vector<std::string>& params)
{
	std::map<int, Client>::iterator clientIt = clients.find(fd);
	if (clientIt == clients.end())
		return ;

	if (params.size() != 1 || params[0].empty())
	{
		queueMessage(fd, ":ircserv 431 * :No nickname given\r\n");
		std::cout << "NICK: missing or invalid parameter" << std::endl;
		return ;
	}

	const std::string& nickname = params[0];
	if (nickname.size() > 9 || !std::isalpha(static_cast<unsigned char>(nickname[0])))
	{
		queueMessage(fd, ":ircserv 432 * " + nickname + " :Erroneous nickname\r\n");
		std::cout << "NICK: invalid nickname" << std::endl;
		return ;
	}

	for (std::size_t i = 0; i < nickname.size(); ++i)
	{
		unsigned char c = static_cast<unsigned char>(nickname[i]);

		if (!std::isalnum(c) && c != '-' && c != '_')
		{
			queueMessage(fd, ":ircserv 432 * " + nickname + " :Erroneous nickname\r\n");
			std::cout << "NICK: invalid nickname" << std::endl;
			return ;
		}
	}
	for (std::map<int, Client>::iterator it = clients.begin();
		it != clients.end(); ++it)
	{
		if (it->first != fd && !it->second.getNickname().empty()
			&& equalsIgnoreCase(it->second.getNickname(), nickname))
		{
			queueMessage(fd, ":ircserv 433 * " + nickname + " :Nickname is already in use\r\n");
			std::cout << "NICK: nickname is already in use" << std::endl;
			return;
		}
	}

	clientIt->second.setNickname(nickname);
	checkRegistration(fd);

	std::cout << "FD " << fd << " changed nickname to " << nickname << std::endl;
}



void Server::handleUser(int fd, const std::vector<std::string>& params)
{
	std::map<int, Client>::iterator it = clients.find(fd);
	if (it == clients.end())
		return ;

	if (params.size() != 4)
	{
		queueMessage(fd, ":ircserv 461 * USER :Not enough parameters\r\n");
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
		queueMessage(fd, ":ircserv 461 * USER :Not enough parameters\r\n");
		std::cout << "USER: username cannot be empty" << std::endl;
		return ;
	}

	it->second.setUsername(params[0]);
	checkRegistration(fd);

	std::cout << "FD " << fd << " set username to " << params[0] << std::endl;

	if (it->second.isRegistered())
		std::cout << "FD " << fd << " is now fully registered!" << std::endl;
}

void Server::handlePrivmsg(int fd, const std::vector<std::string>& params)
{
	std::map<int, Client>::iterator sender = clients.find(fd);
	if (sender == clients.end() || params.size() < 2)
	{
		queueMessage(fd, ":ircserv 461 * PRIVMSG :Not enough parameters\r\n");
		return;
	}
	std::string prefix = ":" + sender->second.getNickname() + "!"
		+ sender->second.getUsername() + "@localhost PRIVMSG " + params[0]
		+ " :" + params[1] + "\r\n";
	if (params[0][0] == '#')
	{
		Channel* channel;
		if (!getChannel(params[0], channel) || !channel->hasMember(fd))
		{
			queueMessage(fd, ":ircserv 442 " + sender->second.getNickname()
				+ " " + params[0] + " :You're not on that channel\r\n");
			return;
		}
		sendToChannel(*channel, fd, prefix);
		return;
	}
	for (std::map<int, Client>::iterator it = clients.begin(); it != clients.end(); ++it)
	{
		if (equalsIgnoreCase(it->second.getNickname(), params[0]))
		{
			queueMessage(it->first, prefix);
			return;
		}
	}
	queueMessage(fd, ":ircserv 401 " + params[0] + " :No such nick\r\n");
}

void Server::handleKick(int fd, const std::vector<std::string>& params)
{
	std::map<int, Client>::iterator actor = clients.find(fd);
	if (actor == clients.end() || params.size() < 2)
	{
		queueMessage(fd, ":ircserv 461 * KICK :Not enough parameters\r\n");
		return;
	}
	Channel* channel;
	if (!getChannel(params[0], channel))
		return;
	if (!channel->isOperator(fd))
	{
		queueMessage(fd, ":ircserv 482 " + params[0] + " :You're not channel operator\r\n");
		return;
	}
	int targetFd = -1;
	for (std::map<int, Client>::iterator it = clients.begin(); it != clients.end(); ++it)
		if (equalsIgnoreCase(it->second.getNickname(), params[1])) targetFd = it->first;
	if (targetFd == -1 || !channel->hasMember(targetFd))
		return;
	std::string reason = params.size() > 2 ? params[2] : params[1];
	std::string message = ":" + actor->second.getNickname() + "!"
		+ actor->second.getUsername() + "@localhost KICK " + params[0] + " "
		+ params[1] + " :" + reason + "\r\n";
	const std::set<int> members = channel->getMembers();
	for (std::set<int>::const_iterator it = members.begin(); it != members.end(); ++it)
		queueMessage(*it, message);
	channel->removeMember(targetFd);
}

void Server::handleInvite(int fd, const std::vector<std::string>& params)
{
	std::map<int, Client>::iterator actor = clients.find(fd);
	if (actor == clients.end() || params.size() < 2)
		return;
	Channel* channel;
	if (!getChannel(params[1], channel) || !channel->isOperator(fd))
		return;
	for (std::map<int, Client>::iterator it = clients.begin(); it != clients.end(); ++it)
	{
		if (equalsIgnoreCase(it->second.getNickname(), params[0]))
		{
			channel->addInvite(it->first);
			queueMessage(it->first, ":" + actor->second.getNickname() + " INVITE "
				+ params[0] + " " + params[1] + "\r\n");
			return;
		}
	}
}

void Server::handleTopic(int fd, const std::vector<std::string>& params)
{
	std::map<int, Client>::iterator actor = clients.find(fd);
	if (actor == clients.end() || params.empty()) return;
	Channel* channel;
	if (!getChannel(params[0], channel) || !channel->hasMember(fd)) return;
	if (params.size() == 1)
	{
		queueMessage(fd, ":ircserv 332 " + actor->second.getNickname() + " "
			+ params[0] + " :" + channel->getTopic() + "\r\n");
		return;
	}
	if (channel->isTopicOperatorsOnly() && !channel->isOperator(fd)) return;
	channel->setTopic(params[1]);
	sendToChannel(*channel, -1, ":" + actor->second.getNickname() + " TOPIC "
		+ params[0] + " :" + params[1] + "\r\n");
}

void Server::handleMode(int fd, const std::vector<std::string>& params)
{
	std::map<int, Client>::iterator actor = clients.find(fd);
	if (actor == clients.end() || params.empty())
		return ;
	Channel* channel;
	if (!getChannel(params[0], channel))
		return ;
	if (params.size() == 1)
	{
		std::string modes = "+";
		if (channel->isInviteOnly()) modes += "i";
		if (channel->isTopicOperatorsOnly()) modes += "t";
		if (!channel->getKey().empty()) modes += "k";
		if (channel->getUserLimit() > 0) modes += "l";
		queueMessage(fd, ":ircserv 324 " + actor->second.getNickname() + " "
			+ params[0] + " " + modes + "\r\n");
		return;
	}
	if (!channel->isOperator(fd))
	{
		queueMessage(fd, ":ircserv 482 " + params[0] + " :You're not channel operator\r\n");
		return;
	}
	bool adding = true;
	std::size_t argument = 2;
	std::string modeChanges;
	std::string modeArguments;
	char lastSign = '\0';
	for (std::size_t i = 0; i < params[1].size(); ++i)
	{
		if (params[1][i] == '+')
		{
			adding = true;
			continue ;
		}
		if (params[1][i] == '-')
		{
			adding = false;
			continue ;
		}

		bool changed = false;
		std::string modeArgument;
		char mode = params[1][i];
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
					continue ;
				modeArgument = params[argument++];
				if (channel->getKey() != modeArgument)
				{
					channel->setKey(modeArgument);
					changed = true;
				}
			}
			else if (!adding && !channel->getKey().empty())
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
					continue ;
				modeArgument = params[argument++];
				char *end = NULL;
				errno = 0;
				long limit = std::strtol(modeArgument.c_str(), &end, 10);
				if (modeArgument.empty() || *end != '\0' || errno == ERANGE
					|| limit < 1
					|| limit > 2147483647L)
					continue ;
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
				continue ;
			modeArgument = params[argument++];
			int targetFd = -1;
			for (std::map<int, Client>::iterator it = clients.begin();
				it != clients.end(); ++it)
			{
				if (equalsIgnoreCase(it->second.getNickname(), modeArgument))
				{
					targetFd = it->first;
					break ;
				}
			}
			if (targetFd == -1)
			{
				queueMessage(fd, ":ircserv 401 " + modeArgument
					+ " :No such nick\r\n");
				continue ;
			}
			if (!channel->hasMember(targetFd))
			{
				queueMessage(fd, ":ircserv 441 " + modeArgument + " "
					+ params[0] + " :They aren't on that channel\r\n");
				continue ;
			}
			if (channel->isOperator(targetFd) == adding)
				continue ;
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
			if ((mode == 'k' && adding) || mode == 'l' || mode == 'o')
			{
				if (!modeArguments.empty())
					modeArguments += " ";
				modeArguments += modeArgument;
			}
		}
	}

	if (!modeChanges.empty())
	{
		std::string message = ":" + actor->second.getNickname() + "!"
			+ actor->second.getUsername() + "@localhost MODE " + params[0]
			+ " " + modeChanges;
		if (!modeArguments.empty())
			message += " " + modeArguments;
		message += "\r\n";
		sendToChannel(*channel, -1, message);
	}
}

void Server::handlePart(int fd, const std::vector<std::string>& params)
{
	if (params.empty()) return;
	Channel* channel;
	if (!getChannel(params[0], channel) || !channel->hasMember(fd)) return;
	std::map<int, Client>::iterator it = clients.find(fd);
	std::string message = ":" + it->second.getNickname() + "!" + it->second.getUsername()
		+ "@localhost PART " + params[0] + "\r\n";
	sendToChannel(*channel, -1, message);
	channel->removeMember(fd);
	if (channel->getMembers().empty()) channels.erase(params[0]);
}

void Server::handleQuit(int fd, const std::vector<std::string>& params)
{
	(void)params;
	disconnectClient(fd);
}



void Server::handleMessage(int fd, const std::string& message)
{
	std::string command;
	std::vector<std::string> params;
	std::string::size_type pos = 0;

	while  (pos < message.size() && message[pos] == ' ')
		++pos;

	std::string::size_type start = pos;

	while (pos < message.size() && message[pos] != ' ')
		++pos;

	command = message.substr(start, pos - start);

	for (std::string::size_type i = 0; i < command.size(); ++i)
		command[i] = static_cast<char>(std::toupper(static_cast<unsigned char>(command[i])));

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
		handlePass(fd, params);
	else if (command == "NICK")
		handleNick(fd, params);
	else if (command == "USER")
		handleUser(fd, params);
	else if (command == "JOIN")
		handleJoin(fd, params);
	else if (command == "PRIVMSG")
		handlePrivmsg(fd, params);
	else if (command == "KICK")
		handleKick(fd, params);
	else if (command == "INVITE")
		handleInvite(fd, params);
	else if (command == "TOPIC")
		handleTopic(fd, params);
	else if (command == "MODE")
		handleMode(fd, params);
	else if (command == "PART")
		handlePart(fd, params);
	else if (command == "QUIT")
		handleQuit(fd, params);
	else
		std::cout << "Unknown or not implemented command: " << command << std::endl;


	for (std::size_t i = 0; i < params.size(); ++i)
	{
		std::cout << "Parameter " << i + 1 << ": " << params[i] << std::endl;
	}
}



void Server::queueMessage(int fd, const std::string& message)
{
	std::map<int, Client>::iterator it = clients.find(fd);
	if (it == clients.end())
		return ;

	it->second.appendToOutputBuffer(message);
	for (std::size_t i = 0; i < pollFds.size(); ++i)
	{
		if (pollFds[i].fd == fd)
		{
			pollFds[i].events |= POLLOUT;
			break ;
		}
	}
}


void Server::sendMessage(int fd)
{
	std::map<int, Client>::iterator it = clients.find(fd);
	if (it == clients.end())
		return ;

	const std::string& buffer = it->second.getOutputBuffer();
	if (buffer.empty())
		return ;

	ssize_t bytesSent = send(fd, buffer.c_str(), buffer.size(), 0);
	if (bytesSent > 0)
		it->second.removeFromOutputBuffer(static_cast<std::size_t>(bytesSent));
	else if (bytesSent == 0)
	{
		disconnectClient(fd);
		return ;
	}
	else
	{
		std::cerr << "send deferred on FD " << fd << std::endl;
	}

	if (!it->second.hasPendingOutput())
	{
		for (std::size_t i = 0; i < pollFds.size(); ++i)
		{
			if (pollFds[i].fd == fd)
			{
				pollFds[i].events &= ~POLLOUT;
				break ;
			}
		}
	}

}



void Server::handleJoin(int fd, const std::vector<std::string>& params)
{
	std::map<int, Client>::iterator clientIt = clients.find(fd);

	if (clientIt == clients.end())
		return;

	if (!clientIt->second.isRegistered())
	{
		queueMessage(fd, ":ircserv 451 * :You have not registered\r\n");
		return;
	}

	// Check parameters
	if (params.empty())
	{
		queueMessage(fd, ":ircserv 461 " + clientIt->second.getNickname()
			+ " JOIN :Not enough parameters\r\n");
		return;
	}

	// Get channel name
	std::string channelName = params[0];

	// Validate channel name
	if (!isValidChannelName(channelName))
	{
		queueMessage(fd, ":ircserv 403 " + channelName + " :No such channel\r\n");
		return;
	}

	// Find or create channel
	std::map<std::string, Channel>::iterator channelIt = channels.find(channelName);

	if (channelIt == channels.end())
	{
		Channel newChannel(channelName);
		channels.insert(std::make_pair(channelName, newChannel));

		channelIt = channels.find(channelName);
	}

	if (channelIt->second.isInviteOnly() && !channelIt->second.isInvited(fd)
		&& !channelIt->second.getMembers().empty())
	{
		queueMessage(fd, ":ircserv 473 " + clientIt->second.getNickname() + " "
			+ channelName + " :Cannot join channel (+i)\r\n");
		return;
	}
	if (!channelIt->second.getKey().empty()
		&& (params.size() < 2 || params[1] != channelIt->second.getKey()))
	{
		queueMessage(fd, ":ircserv 475 " + clientIt->second.getNickname() + " "
			+ channelName + " :Cannot join channel (+k)\r\n");
		return;
	}
	if (channelIt->second.getUserLimit() > 0
		&& static_cast<int>(channelIt->second.getMembers().size())
		>= channelIt->second.getUserLimit())
	{
		queueMessage(fd, ":ircserv 471 " + clientIt->second.getNickname() + " "
			+ channelName + " :Cannot join channel (+l)\r\n");
		return;
	}

	// Check if client is already a member
	const std::set<int>& members = channelIt->second.getMembers();

	if (members.find(fd) != members.end())
	{
		queueMessage(fd, ":ircserv 443 " + clientIt->second.getNickname()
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
		queueMessage(*it, message);
	}


	std::cout << clientIt->second.getNickname() << " joined "
		<< channelName << std::endl;
}
