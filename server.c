#include "server.h"

int chat_serv_sock_fd; //server socket

/////////////////////////////////////////////
// USE THESE LOCKS AND COUNTER TO SYNCHRONIZE

int numReaders = 0; // keep count of the number of readers

pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;  // mutex lock
pthread_mutex_t rw_lock = PTHREAD_MUTEX_INITIALIZER;  // read/write lock

/////////////////////////////////////////////


char const *server_MOTD = "Thanks for connecting to the BisonChat Server.\n\nchat>";

struct node *head = NULL;    // list of all connected users
struct room *rooms = NULL;   // list of all rooms


/////////////////////////////////////////////
// Readers-Writers (textbook solution, readers preferred)
//
//  - mutex   protects numReaders
//  - rw_lock is held by the writer, or by the group of readers as a whole
//    (the first reader in locks it, the last reader out unlocks it)
/////////////////////////////////////////////

void start_read(void) {
   pthread_mutex_lock(&mutex);
   numReaders++;
   if(numReaders == 1)              // first reader locks out writers
      pthread_mutex_lock(&rw_lock);
   pthread_mutex_unlock(&mutex);
}

void end_read(void) {
   pthread_mutex_lock(&mutex);
   numReaders--;
   if(numReaders == 0)              // last reader lets writers back in
      pthread_mutex_unlock(&rw_lock);
   pthread_mutex_unlock(&mutex);
}

void start_write(void) {
   pthread_mutex_lock(&rw_lock);
}

void end_write(void) {
   pthread_mutex_unlock(&rw_lock);
}


int main(int argc, char **argv) {
   sigset_t sigint_set, old_set;

   signal(SIGINT, sigintHandler);
   signal(SIGPIPE, SIG_IGN);   // writing to a closed socket must not kill the server

   //////////////////////////////////////////////////////
   // create the default room for all clients to join when
   // initially connecting
   //////////////////////////////////////////////////////
   rooms = insertRoom(rooms, DEFAULT_ROOM);

   // Open server socket
   chat_serv_sock_fd = get_server_socket();

   // step 3: get ready to accept connections
   if(start_server(chat_serv_sock_fd, BACKLOG) == -1) {
      printf("start server error\n");
      exit(1);
   }

   printf("Server Launched! Listening on PORT: %d\n", PORT);

   // Client threads are created with SIGINT blocked, so Ctrl-C is always
   // handled by this main thread (which never holds a lock). That lets the
   // handler safely take the write lock while it shuts everything down.
   sigemptyset(&sigint_set);
   sigaddset(&sigint_set, SIGINT);

   //Main execution loop
   while(1) {
      //Accept a connection, start a thread
      int new_client = accept_client(chat_serv_sock_fd);
      if(new_client != -1) {
         pthread_t new_client_thread;

         // give each thread its own copy of the socket number; passing
         // &new_client would race with the next accept()
         int *client_sock = malloc(sizeof(int));
         *client_sock = new_client;

         pthread_sigmask(SIG_BLOCK, &sigint_set, &old_set);
         if(pthread_create(&new_client_thread, NULL, client_receive, (void *)client_sock) != 0) {
            perror("pthread_create");
            close(new_client);
            free(client_sock);
         }
         else
            pthread_detach(new_client_thread);   // no one joins client threads
         pthread_sigmask(SIG_SETMASK, &old_set, NULL);
      }
   }

   close(chat_serv_sock_fd);
}


int get_server_socket(void) {
    int opt = TRUE;
    int master_socket;
    struct sockaddr_in address;

    //create a master socket
    if( (master_socket = socket(AF_INET , SOCK_STREAM , 0)) == 0)
    {
        perror("socket failed");
        exit(EXIT_FAILURE);
    }

    //set master socket to allow multiple connections ,
    //this is just a good habit, it will work without this
    if( setsockopt(master_socket, SOL_SOCKET, SO_REUSEADDR, (char *)&opt,
          sizeof(opt)) < 0 )
    {
        perror("setsockopt");
        exit(EXIT_FAILURE);
    }

    //type of socket created
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons( PORT );

    //bind the socket to localhost port 8888
    if (bind(master_socket, (struct sockaddr *)&address, sizeof(address))<0)
    {
        perror("bind failed");
        exit(EXIT_FAILURE);
    }

   return master_socket;
}


int start_server(int serv_socket, int backlog) {
   int status = 0;
   if ((status = listen(serv_socket, backlog)) == -1) {
      printf("socket listen error\n");
   }
   return status;
}


int accept_client(int serv_sock) {
   int reply_sock_fd = -1;
   socklen_t sin_size = sizeof(struct sockaddr_storage);
   struct sockaddr_storage client_addr;

   // accept a connection request from a client
   // the returned file descriptor from accept will be used
   // to communicate with this client.
   if ((reply_sock_fd = accept(serv_sock,(struct sockaddr *)&client_addr, &sin_size)) == -1) {
      printf("socket accept error\n");
   }
   return reply_sock_fd;
}


/* Handle SIGINT (CTRL+C) */
void sigintHandler(int sig_num) {
   struct node *user;
   char msg[MAXBUFF];

   printf("\nServer shutting down in %d seconds...\n", SHUTDOWN_DELAY);

   // Take the write lock: waits for any in-progress command to finish and
   // keeps every client thread out of the data structures from now on.
   start_write();

   // Stretch goal: warn everyone before going down
   snprintf(msg, sizeof(msg),
            "\n::SERVER> The server is shutting down in %d seconds. Goodbye!\n",
            SHUTDOWN_DELAY);
   for(user = head; user != NULL; user = user->next)
      send(user->socket, msg, strlen(msg), 0);

   sleep(SHUTDOWN_DELAY);

   //////////////////////////////////////////////////////////
   //Closing client sockets and freeing memory from user list
   //////////////////////////////////////////////////////////

   printf("--------CLOSING ACTIVE USERS--------\n");

   for(user = head; user != NULL; user = user->next) {
      printf("Closing %s (socket %d)\n", user->username, user->socket);
      shutdown(user->socket, SHUT_RDWR);
      close(user->socket);
   }

   freeUsers(head);     // frees every user and their DM lists
   head = NULL;
   freeRooms(rooms);    // frees every room and its member list
   rooms = NULL;

   close(chat_serv_sock_fd);

   printf("Server shut down cleanly.\n");
   exit(0);   // still holding the write lock, so no client thread touches freed memory
}
