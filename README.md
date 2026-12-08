*This project has been created as part of the 42 curriculum by anavagya, davihako, dgrigor2.*

# ft_irc

## Description

**ft_irc** is a 42 school project focused on implementing an Internet Relay Chat (IRC) server using C++98.

The goal of this project is to develop a functional IRC server that allows multiple clients to connect, communicate with each other, and interact through channels.

The server follows the IRC protocol and supports communication with existing IRC clients such as **Netcat** and **Irssi**.

Through this project, we explore network programming, TCP/IP communication, socket management, non-blocking I/O, and client-server architecture.

### Main Features

- TCP socket-based server.
- Multiple simultaneous client connections.
- Non-blocking I/O using `poll()`.
- Client authentication using a connection password.
- Client registration with nickname and username.
- Channel creation and management.
- Private messages between clients.
- Channel messages and broadcasts.
- Channel operator privileges.
- Channel invitation and access management.
- Graceful client disconnection.

### Supported IRC Commands

| Command | Description |
|---|---|
| `PASS` | Authenticate with the server password. |
| `NICK` | Set or change a nickname. |
| `USER` | Register a username. |
| `JOIN` | Join or create a channel. |
| `PART` | Leave a channel. |
| `PRIVMSG` | Send a private or channel message. |
| `KICK` | Remove a client from a channel. |
| `INVITE` | Invite a client to a channel. |
| `TOPIC` | View or change a channel topic. |
| `MODE` | Change channel modes and operator privileges. |
| `QUIT` | Disconnect from the server. |

## Instructions

### Requirements

- A C++ compiler supporting C++98.
- GNU Make.
- Linux or a Unix-like environment.
- Netcat or Irssi for testing.

### Compilation

Clone the repository:

```bash
git clone git@github.com:AniAvg/FT_IRC.git
cd FT_IRC
```

Compile the project:

```bash
make
```

Available Makefile targets:

```bash
make        # Compile the project
make clean  # Remove object files
make fclean # Remove object files and executable
make re     # Rebuild everything
```

### Execution

Run the server with a port number and a connection password:

```bash
./ircserv <port> <password>
```

Example:

```bash
./ircserv 6000 mypassword
```

The server will start listening for incoming client connections.

### Connecting with Netcat

Open another terminal:

```bash
nc -C localhost 6000
```

Register your client:

```irc
PASS mypassword
NICK bob
USER bob 0 * :Bob
```

Join a channel:

```irc
JOIN #42
```

Send a message to the channel:

```irc
PRIVMSG #42 :Hello everyone!
```

### Connecting with Irssi

You can also use Irssi to connect to the server:

```bash
irssi
```

Inside Irssi:

```irc
/connect 127.0.0.1 6000 mypassword
/nick bob
/join #42
```

## Technical Choices

### C++98

The project is implemented using C++98, as required by the subject. No external libraries or Boost are used.

### TCP/IP Sockets

The server uses TCP sockets to establish reliable connections with multiple IRC clients.

### Non-blocking I/O

Sockets are configured in non-blocking mode to prevent the server from being blocked while waiting for client communication.

### poll()

The `poll()` system call monitors multiple file descriptors simultaneously. It allows the server to handle multiple clients without creating a separate thread for each connection.

### Client and Channel Management

The project uses C++ classes to organize its functionality:

- `Server`: Manages the listening socket, client connections, and the main event loop.
- `Client`: Stores client information, registration status, and communication buffers.
- `Channel`: Manages channel members, operators, invitations, and channel settings.
- `CommandHandler`: Handles IRC commands and their corresponding operations.

## Work Distribution

The project was divided into three main areas to distribute responsibilities as equally as possible.

### anavagya

- Server architecture and initialization.
- TCP socket creation and configuration.
- Client connection and disconnection management.
- Non-blocking socket configuration.
- Main event loop and `poll()` implementation.
- Client communication and message buffering.

### davihako

- Client registration and authentication logic.
- Nickname and username management.
- IRC command parsing and handling.
- Private messaging between clients.
- Server responses and error handling.

### dgrigor2

- Channel management and implementation.
- Channel membership and operator management.
- Channel-related commands: `JOIN`, `PART`, `TOPIC`, `KICK`, and `INVITE`.
- Channel modes and permissions.
- Integration testing and documentation.

## Resources

The following resources were useful during the development of this project.

### Documentation and References

- [RFC 1459 – Internet Relay Chat Protocol](https://www.rfc-editor.org/info/rfc1459/#section-2.3) – Reference for IRC protocol concepts, messages, and commands.
- [RFC 2812 – Internet Relay Chat: Client Protocol](https://www.rfc-editor.org/rfc/rfc2812) – Additional reference for IRC client protocol specifications.
- [Linux Manual Pages – socket()](https://man7.org/linux/man-pages/man2/socket.2.html) – Socket creation and management.
- [Linux Manual Pages – poll()](https://man7.org/linux/man-pages/man2/poll.2.html) – Monitoring multiple file descriptors.
- [Linux Manual Pages – bind()](https://man7.org/linux/man-pages/man2/bind.2.html) – Assigning addresses to sockets.
- [Linux Manual Pages – accept()](https://man7.org/linux/man-pages/man2/accept.2.html) – Accepting incoming client connections.
- [Beej's Guide to Network Programming](https://beej.us/guide/bgnet/) – Introduction to network programming and socket communication.
- [Irssi Documentation](https://irssi.org/documentation/) – IRC client documentation and testing reference.

### AI Usage

AI tools, including ChatGPT and GitHub Copilot, were used as supplementary learning and development tools throughout the project.

They were used for:

- Understanding networking concepts such as TCP/IP, sockets, `bind()`, `listen()`, `accept()`, and `poll()`.
- Understanding the IRC protocol and the behavior of IRC commands.
- Explaining C++98 concepts and system functions.
- Debugging assistance and identifying potential implementation issues.
- Reviewing code logic and discussing possible edge cases.
- Assistance with testing scenarios and error handling.
- Improving project documentation and README structure.

AI-generated suggestions were reviewed, adapted, and tested by the team. The team remained responsible for understanding, implementing, and validating the final solution.

---

**This project was developed as part of the 42 curriculum.**
