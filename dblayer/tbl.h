#ifndef _TBL_H_
#define _TBL_H_
#include <stdbool.h>

#define VARCHAR 1
#define INT 2
#define LONG 3
#define SHORT 4

typedef char byte;

typedef struct
{
    char *name;
    int type; // one of VARCHAR, INT, LONG
} ColumnDesc;

typedef struct
{
    int numColumns;
    ColumnDesc **columns; // array of column descriptors
} Schema;

typedef struct
{
    Schema *schema;
    int fd;
    int lastPageNum;

} Table;

typedef int RecId;

int Table_Open(char *fname, Schema *schema, bool overwrite, Table **table);

int Table_Insert(Table *t, byte *record, int len, RecId *rid);

int Table_Get(Table *t, RecId rid, byte *record, int maxlen);

void Table_Close(Table *);

typedef void (*ReadFunc)(void *callbackObj, RecId rid, byte *row, int len);

void Table_Scan(Table *tbl, void *callbackObj, ReadFunc callbackfn);

int getLen(int slot, byte *pageBuf);
int getNumSlots(byte *pageBuf);
void setNumSlots(byte *pageBuf, int nslots);
int getNthSlotOffset(int slot, char *pageBuf);
void setNthSlotOffset(int slot, char *pageBuf, int value);
void setNthSlotLength(int slot, char *pageBuf, int length);
int getFreeSpaceOffset(char *pageBuf);
void setFreeSpaceOffset(int offset, char *pageBuf);
int getFreeSpace(char *pageBuf);

#endif
