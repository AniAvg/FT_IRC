#include "Server.hpp"

static volatile sig_atomic_t shutdownRequested = 0;

static void handleShutdownSignal(int signalNumber)
{
	(void)signalNumber;
	shutdownRequested = 1;
}

Server::Server(int port, const std::string& password) : listeningFd(-1), port(port), password(password)
{}

Server::~Server()
{
	cleanup();
}


void Server::init()
{
	//create socket
	listeningFd = socket(AF_INET, SOCK_STREAM, 0);
	if (listeningFd == -1)
		throw std::runtime_error(std::string("socket: ") + std::strerror(errno));

	if (signal(SIGPIPE, SIG_IGN) == SIG_ERR)
		throw std::runtime_error("Signal: failed to ignore SIGPIPE");

	struct sigaction shutdownAction;
	std::memset(&shutdownAction, 0, sizeof(shutdownAction));
	shutdownAction.sa_handler = handleShutdownSignal;
	sigemptyset(&shutdownAction.sa_mask);
	shutdownRequested = 0;
	if (sigaction(SIGINT, &shutdownAction, NULL) == -1
		|| sigaction(SIGTERM, &shutdownAction, NULL) == -1)
		throw std::runtime_error(std::string("sigaction: ") + std::strerror(errno));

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

	while (!shutdownRequested)
	{
		int result = poll(&pollFds[0], pollFds.size(), -1);

		if (result == -1)
		{
			if (errno == EINTR)
			{
				if (shutdownRequested)
					break ;
				continue ;
			}

			throw std::runtime_error(std::string("poll: ") + std::strerror(errno));
		}

		if (shutdownRequested)
			break ;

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
			{
				handleClient(fd);
				if (clients.find(fd) == clients.end())
					continue ;
			}
			if (events & POLLOUT)
				sendMessage(fd);
			if (clients.find(fd) != clients.end() && (events & (POLLHUP | POLLERR | POLLNVAL)))
				disconnectClient(fd);
		}
	}
	cleanup();
}

void Server::cleanup()
{
	if (listeningFd != -1)
	{
		close(listeningFd);
		listeningFd = -1;
	}

	while (!clients.empty())
		disconnectClient(clients.begin()->first);

	channels.clear();
	pollFds.clear();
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
	}
}



void Server::handleClient(int fd)
{
	char buffer[512];

	ssize_t bytesReceived = recv(fd, buffer, sizeof(buffer), 0);

	if (bytesReceived > 0)
	{
		std::map<int, Client>::iterator it = clients.find(fd);
		if (it == clients.end())
			return ;

		it->second.appendToInputBuffer(std::string(buffer, static_cast<std::size_t>(bytesReceived)));

		std::string message;
		while (it->second.extractMessage(message))
		{
			CommandHandler::handleMessage(*this, fd, message);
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
		if (errno == EAGAIN || errno == EWOULDBLOCK)
			return ;

		if (errno == EINTR)
			return ;

		std::cerr << "recv failed on FD " << fd << ": " << strerror(errno) << std::endl;
		disconnectClient(fd);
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



void Server::handlePing(int fd, const std::vector<std::string>& params)
{
	if (params.empty())
	{
		queueMessage(fd, ":ircserv 409 * :No origin specified\r\n");
		return ;
	}

	std::string response = ":ircserv PONG ircserv :" + params[0] + "\r\n";
	queueMessage(fd, response);
}


void Server::handleCap(int fd, const std::vector<std::string>& params)
{
	if (params.empty())
	{
		queueMessage(fd, ":ircserv 461 * CAP :Not enough parameters\r\n");
		return ;
	}

	std::string subCommand = params[0];
	std::string target = "*";
	std::map<int, Client>::iterator it = clients.find(fd);

	if (it != clients.end() && !it->second.getNickname().empty())
		target = it->second.getNickname();

	if (subCommand == "LS")
	{
		queueMessage(fd, ":ircserv CAP " + target + " LS :\r\n");
	}
	else if (subCommand == "LIST")
	{
		queueMessage(fd, ":ircserv CAP " + target + " LIST :\r\n");
	}
	else if (subCommand == "REQ")
	{
		if (params.size() < 2)
		{
			queueMessage(fd, ":ircserv 461 " + target + " CAP :Not enough parameters\r\n");
			return ;
		}

		queueMessage(fd, ":ircserv CAP " + target +
			" NAK :" + params[1] + "\r\n");
	}
	else if (subCommand == "END")
		return ;
	else
	{
		queueMessage(fd, ":ircserv 410 " + target + " " +
			subCommand + " :Invalid CAP subcommand\r\n");
	}
}
