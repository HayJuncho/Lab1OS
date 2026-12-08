#ifndef LIST_H
#define LIST_H

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>

#define NAME_LEN 30   // max length (incl. '\0') of a username or room name

/*
 * A member is just a socket descriptor. It is used for:
 *   - the list of users inside a room
 *   - the list of users a user is directly connected (DM) to
 * Storing sockets (not names) means a "login" rename is automatically
 * reflected in every room and DM.
 */
struct member {
   int socket;
   struct member *next;
};

/* A connected user. */
struct node {
   char username[NAME_LEN];
   int socket;
   struct member *dms;      // users this user is directly connected to
   struct node *next;
};

/* A chat room. */
struct room {
   char name[NAME_LEN];
   struct member *members;  // users in this room
   struct room *next;
};


/////////////////// USERLIST //////////////////////////

//insert node at the first location
struct node* insertFirstU(struct node *head, int socket, char *username);

//find a node with given username
struct node* findU(struct node *head, char* username);

//find a node with given socket
struct node* findUBySocket(struct node *head, int socket);

//remove (and free) the user with the given socket; returns the new head
struct node* removeU(struct node *head, int socket);

//free every user in the list
void freeUsers(struct node *head);


/////////////////// MEMBER LIST (rooms / DMs) //////////

//add socket to the list if not already there; returns the new head
struct member* addMember(struct member *head, int socket);

//remove socket from the list (if present); returns the new head
struct member* removeMember(struct member *head, int socket);

//is socket in the list?
bool hasMember(struct member *head, int socket);

//free every member in the list
void freeMembers(struct member *head);


/////////////////// ROOMLIST //////////////////////////

//add a new room at the front of the list (if the name is not taken)
struct room* insertRoom(struct room *head, char *name);

//find a room by name
struct room* findRoom(struct room *head, char *name);

//remove socket from every room
void removeFromAllRooms(struct room *head, int socket);

//free every room (and its member list)
void freeRooms(struct room *head);

#endif
