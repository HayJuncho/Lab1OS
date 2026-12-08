#include "server.h"

#define DEFAULT_ROOM "Lobby"
#define PROMPT "\nchat>"

// USE THESE LOCKS AND COUNTER TO SYNCHRONIZE
extern int numReaders;
extern pthread_mutex_t rw_lock;
extern pthread_mutex_t mutex;

extern struct node *head;    // all users
extern struct room *rooms;   // all rooms

extern char const *server_MOTD;


char *trimwhitespace(char *str)
{
  char *end;

  // Trim leading space
  while(isspace((unsigned char)*str)) str++;

  if(*str == 0)  // All spaces?
    return str;

  // Trim trailing space
  end = str + strlen(str) - 1;
  while(end > str && isspace((unsigned char)*end)) end--;

  // Write new null terminator character
  end[1] = '\0';

  return str;
}

/* Send msg to the client followed by the chat> prompt. */
static void reply(int client, const char *msg) {
   char out[MAXBUFF];
   snprintf(out, sizeof(out), "%s%s", msg, PROMPT);
   send(client, out, strlen(out), 0);
}

/* Append to buf without overflowing it. */
static void append(char *buf, size_t size, const char *text) {
   size_t len = strlen(buf);
   if(len < size - 1)
      snprintf(buf + len, size - len, "%s", text);
}

/* Do users a and b share at least one room? (caller holds a lock) */
static bool share_room(int a, int b) {
   struct room *r;
   for(r = rooms; r != NULL; r = r->next)
      if(hasMember(r->members, a) && hasMember(r->members, b))
         return true;
   return false;
}

/* Remove a user from every room, every DM and the user list. */
static void remove_user(int client) {
   struct node *u;

   start_write();
   removeFromAllRooms(rooms, client);
   for(u = head; u != NULL; u = u->next)
      u->dms = removeMember(u->dms, client);
   head = removeU(head, client);
   end_write();
}


/*
 *Main thread for each client.  Receives all messages
 *and passes the data off to the correct function.  Receives
 *a pointer to the file descriptor for the socket the thread
 *should listen on
 */
void *client_receive(void *ptr) {
   int client = *(int *) ptr;  // socket
   free(ptr);                  // malloc'd by main() for this thread

   int received, argc;
   char buffer[MAXBUFF];          // raw data from the client
   char cmd[MAXBUFF];             // copy of the line that strtok can chop up
   char msg[MAXBUFF];             // reply text
   char out[MAXBUFF];             // formatted chat message
   char username[NAME_LEN];
   char *line, *arguments[80];

   struct node *currentUser, *me, *target;
   struct room *room;

   send(client, server_MOTD, strlen(server_MOTD), 0); // Send Welcome Message of the Day.

   // Creating the guest user name, and add the GUEST to the DEFAULT ROOM (i.e. Lobby)
   snprintf(username, sizeof(username), "guest%d", client);

   start_write();
   head = insertFirstU(head, client, username);
   room = findRoom(rooms, DEFAULT_ROOM);
   if(room != NULL)
      room->members = addMember(room->members, client);
   end_write();

   while (1) {

      received = read(client, buffer, MAXBUFF - 1);
      if(received <= 0)          // client hung up (0) or socket error (-1)
         break;

      buffer[received] = '\0';
      line = trimwhitespace(buffer);   // strip spaces and telnet's \r\n

      if(*line == '\0') {              // empty line: just show the prompt again
         send(client, "chat>", 5, 0);
         continue;
      }

      /////////////////////////////////////////////////////
      // 1. Tokenize the input (split it on whitespace)
      strcpy(cmd, line);
      argc = 0;
      arguments[argc] = strtok(cmd, " \t\r\n");
      while(arguments[argc] != NULL && argc < 79)
         arguments[++argc] = strtok(NULL, " \t\r\n");

      // Arg[0] = command
      // Arg[1] = user or room

      /////////////////////////////////////////////////////
      // 2. Execute command

      if(strcmp(arguments[0], "create") == 0)
      {
         if(argc < 2)
            snprintf(msg, sizeof(msg), "Usage: create <room>");
         else if(strlen(arguments[1]) >= NAME_LEN)
            snprintf(msg, sizeof(msg), "Room name is too long (max %d characters).", NAME_LEN - 1);
         else {
            printf("create room: %s\n", arguments[1]);
            start_write();
            if(findRoom(rooms, arguments[1]) != NULL)
               snprintf(msg, sizeof(msg), "Room %s already exists.", arguments[1]);
            else {
               rooms = insertRoom(rooms, arguments[1]);
               snprintf(msg, sizeof(msg), "Room %s created.", arguments[1]);
            }
            end_write();
         }
         reply(client, msg);
      }
      else if (strcmp(arguments[0], "join") == 0)
      {
         if(argc < 2)
            snprintf(msg, sizeof(msg), "Usage: join <room>");
         else {
            printf("join room: %s\n", arguments[1]);
            start_write();
            room = findRoom(rooms, arguments[1]);
            if(room == NULL)
               snprintf(msg, sizeof(msg), "Room %s does not exist.", arguments[1]);
            else if(hasMember(room->members, client))
               snprintf(msg, sizeof(msg), "You are already in room %s.", arguments[1]);
            else {
               room->members = addMember(room->members, client);
               snprintf(msg, sizeof(msg), "Joined room %s.", arguments[1]);
            }
            end_write();
         }
         reply(client, msg);
      }
      else if (strcmp(arguments[0], "leave") == 0)
      {
         if(argc < 2)
            snprintf(msg, sizeof(msg), "Usage: leave <room>");
         else {
            printf("leave room: %s\n", arguments[1]);
            start_write();
            room = findRoom(rooms, arguments[1]);
            if(room == NULL)
               snprintf(msg, sizeof(msg), "Room %s does not exist.", arguments[1]);
            else if(!hasMember(room->members, client))
               snprintf(msg, sizeof(msg), "You are not in room %s.", arguments[1]);
            else {
               room->members = removeMember(room->members, client);
               snprintf(msg, sizeof(msg), "Left room %s.", arguments[1]);
            }
            end_write();
         }
         reply(client, msg);
      }
      else if (strcmp(arguments[0], "connect") == 0)
      {
         if(argc < 2)
            snprintf(msg, sizeof(msg), "Usage: connect <user>");
         else {
            printf("connect to user: %s \n", arguments[1]);
            start_write();
            me = findUBySocket(head, client);
            target = findU(head, arguments[1]);
            if(target == NULL)
               snprintf(msg, sizeof(msg), "User %s does not exist.", arguments[1]);
            else if(target->socket == client)
               snprintf(msg, sizeof(msg), "You cannot connect to yourself.");
            else if(hasMember(me->dms, target->socket))
               snprintf(msg, sizeof(msg), "You are already connected to %s.", arguments[1]);
            else {
               // a DM goes both ways
               me->dms = addMember(me->dms, target->socket);
               target->dms = addMember(target->dms, client);
               snprintf(msg, sizeof(msg), "Connected to %s.", arguments[1]);
            }
            end_write();
         }
         reply(client, msg);
      }
      else if (strcmp(arguments[0], "disconnect") == 0)
      {
         if(argc < 2)
            snprintf(msg, sizeof(msg), "Usage: disconnect <user>");
         else {
            printf("disconnect from user: %s\n", arguments[1]);
            start_write();
            me = findUBySocket(head, client);
            target = findU(head, arguments[1]);
            if(target == NULL)
               snprintf(msg, sizeof(msg), "User %s does not exist.", arguments[1]);
            else if(!hasMember(me->dms, target->socket))
               snprintf(msg, sizeof(msg), "You are not connected to %s.", arguments[1]);
            else {
               me->dms = removeMember(me->dms, target->socket);
               target->dms = removeMember(target->dms, client);
               snprintf(msg, sizeof(msg), "Disconnected from %s.", arguments[1]);
            }
            end_write();
         }
         reply(client, msg);
      }
      else if (strcmp(arguments[0], "rooms") == 0)
      {
         printf("List all the rooms\n");

         strcpy(msg, "Rooms:\n");
         start_read();
         for(room = rooms; room != NULL; room = room->next) {
            append(msg, sizeof(msg), "  ");
            append(msg, sizeof(msg), room->name);
            if(hasMember(room->members, client))
               append(msg, sizeof(msg), " (joined)");
            append(msg, sizeof(msg), "\n");
         }
         end_read();
         reply(client, msg);
      }
      else if (strcmp(arguments[0], "users") == 0)
      {
         printf("List all the users\n");

         strcpy(msg, "Users:\n");
         start_read();
         me = findUBySocket(head, client);
         for(currentUser = head; currentUser != NULL; currentUser = currentUser->next) {
            append(msg, sizeof(msg), "  ");
            append(msg, sizeof(msg), currentUser->username);
            if(currentUser->socket == client)
               append(msg, sizeof(msg), " (you)");
            else if(me != NULL && hasMember(me->dms, currentUser->socket))
               append(msg, sizeof(msg), " (DM)");
            append(msg, sizeof(msg), "\n");
         }
         end_read();
         reply(client, msg);
      }
      else if (strcmp(arguments[0], "login") == 0)
      {
         //rename their guestID to username. Rooms and DMs store the socket,
         //so they automatically show the updated username.
         if(argc < 2)
            snprintf(msg, sizeof(msg), "Usage: login <username>");
         else if(strlen(arguments[1]) >= NAME_LEN)
            snprintf(msg, sizeof(msg), "Username is too long (max %d characters).", NAME_LEN - 1);
         else if(strncmp(arguments[1], "guest", 5) == 0)
            snprintf(msg, sizeof(msg), "Usernames starting with \"guest\" are reserved.");
         else {
            printf("login: %s\n", arguments[1]);
            start_write();
            target = findU(head, arguments[1]);
            me = findUBySocket(head, client);
            if(target != NULL && target != me)
               snprintf(msg, sizeof(msg), "Username %s is already taken.", arguments[1]);
            else {
               strcpy(me->username, arguments[1]);
               snprintf(msg, sizeof(msg), "Logged in as %s.", arguments[1]);
            }
            end_write();
         }
         reply(client, msg);
      }
      else if (strcmp(arguments[0], "help") == 0 )
      {
         reply(client,
               "login <username> - \"login with username\" \n"
               "create <room> - \"create a room\" \n"
               "join <room> - \"join a room\" \n"
               "leave <room> - \"leave a room\" \n"
               "users - \"list all users\" \n"
               "rooms -  \"list all rooms\" \n"
               "connect <user> - \"connect to user\" \n"
               "disconnect <user> - \"disconnect from user\" \n"
               "exit - \"exit chat\" ");
      }
      else if (strcmp(arguments[0], "exit") == 0 || strcmp(arguments[0], "logout") == 0)
      {
         send(client, "Goodbye!\n", 9, 0);
         break;   // cleanup happens after the loop
      }
      else {
         /////////////////////////////////////////////////////////////
         // 3. sending a message
         //
         // Send "::[userfrom]> <message>" followed by the chat> prompt to
         // every user who shares a room with the sender or has a DM with them.
         int sent = 0;

         start_read();
         me = findUBySocket(head, client);
         snprintf(out, sizeof(out), "\n::%s> %s%s", me ? me->username : "unknown", line, PROMPT);

         for(currentUser = head; currentUser != NULL; currentUser = currentUser->next) {
            if(currentUser->socket == client)   // dont send to yourself
               continue;

            if(share_room(client, currentUser->socket) ||
               (me != NULL && hasMember(me->dms, currentUser->socket))) {
               send(currentUser->socket, out, strlen(out), 0);
               sent++;
            }
         }
         end_read();

         if(sent == 0)
            reply(client, "(nobody received that - join a room or connect to a user)");
         else
            send(client, "chat>", 5, 0);
      }
   }

   // exit/logout or the client disconnected:
   // remove the user from all rooms and direct connections, then close the socket.
   remove_user(client);
   close(client);
   printf("client on socket %d disconnected\n", client);
   return NULL;
}
