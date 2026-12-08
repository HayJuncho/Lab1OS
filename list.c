#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include "list.h"

/*
 * NOTE: none of these functions lock anything. The caller (server code)
 * is responsible for holding the read or write lock while using them.
 */

/////////////////// USERLIST //////////////////////////

//insert link at the first location
struct node* insertFirstU(struct node *head, int socket, char *username) {

   if(findU(head,username) == NULL) {

       //create a link
       struct node *link = (struct node*) malloc(sizeof(struct node));

       link->socket = socket;
       strncpy(link->username, username, NAME_LEN - 1);
       link->username[NAME_LEN - 1] = '\0';
       link->dms = NULL;

       //point it to old first node
       link->next = head;

       //point first to new first node
       head = link;
   }
   else
       printf("Duplicate: %s\n", username);
   return head;
}

//find a link with given user
struct node* findU(struct node *head, char* username) {
   struct node *current = head;

   while(current != NULL) {
      if(strcmp(current->username, username) == 0)
         return current;
      current = current->next;
   }
   return NULL;
}

//find a link with given socket
struct node* findUBySocket(struct node *head, int socket) {
   struct node *current = head;

   while(current != NULL) {
      if(current->socket == socket)
         return current;
      current = current->next;
   }
   return NULL;
}

//remove (and free) the user with the given socket
struct node* removeU(struct node *head, int socket) {
   struct node *current = head, *prev = NULL;

   while(current != NULL && current->socket != socket) {
      prev = current;
      current = current->next;
   }

   if(current == NULL)        // not found
      return head;

   if(prev == NULL)
      head = current->next;
   else
      prev->next = current->next;

   freeMembers(current->dms);
   free(current);
   return head;
}

void freeUsers(struct node *head) {
   struct node *next;

   while(head != NULL) {
      next = head->next;
      freeMembers(head->dms);
      free(head);
      head = next;
   }
}


/////////////////// MEMBER LIST (rooms / DMs) //////////

struct member* addMember(struct member *head, int socket) {
   struct member *m;

   if(hasMember(head, socket))
      return head;

   m = (struct member*) malloc(sizeof(struct member));
   m->socket = socket;
   m->next = head;
   return m;
}

struct member* removeMember(struct member *head, int socket) {
   struct member *current = head, *prev = NULL;

   while(current != NULL && current->socket != socket) {
      prev = current;
      current = current->next;
   }

   if(current == NULL)
      return head;

   if(prev == NULL)
      head = current->next;
   else
      prev->next = current->next;

   free(current);
   return head;
}

bool hasMember(struct member *head, int socket) {
   while(head != NULL) {
      if(head->socket == socket)
         return true;
      head = head->next;
   }
   return false;
}

void freeMembers(struct member *head) {
   struct member *next;

   while(head != NULL) {
      next = head->next;
      free(head);
      head = next;
   }
}


/////////////////// ROOMLIST //////////////////////////

struct room* insertRoom(struct room *head, char *name) {
   struct room *r;

   if(findRoom(head, name) != NULL) {
      printf("Duplicate room: %s\n", name);
      return head;
   }

   r = (struct room*) malloc(sizeof(struct room));
   strncpy(r->name, name, NAME_LEN - 1);
   r->name[NAME_LEN - 1] = '\0';
   r->members = NULL;
   r->next = head;
   return r;
}

struct room* findRoom(struct room *head, char *name) {
   while(head != NULL) {
      if(strcmp(head->name, name) == 0)
         return head;
      head = head->next;
   }
   return NULL;
}

void removeFromAllRooms(struct room *head, int socket) {
   while(head != NULL) {
      head->members = removeMember(head->members, socket);
      head = head->next;
   }
}

void freeRooms(struct room *head) {
   struct room *next;

   while(head != NULL) {
      next = head->next;
      freeMembers(head->members);
      free(head);
      head = next;
   }
}
