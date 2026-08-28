
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "tbl.h"
#include "codec.h"
#include "../pflayer/pf.h"
#include <fcntl.h>
#include <sys/types.h>
#include <sys/stat.h>

# define SLOT_SIZE 8
#define SLOT_COUNT_OFFSET 4
#define checkerr(err) {if (err < 0) {PF_PrintError(); exit(EXIT_FAILURE);}}

int  getLen(int slot, byte *pageBuf){

    int* len =  (int*)(pageBuf +SLOT_COUNT_OFFSET+4+ slot*SLOT_SIZE+4);
    return *len;
};
int  getNumSlots(byte *pageBuf){
    int *numSlot=(int*)(pageBuf+SLOT_COUNT_OFFSET) ;
    return *numSlot;
};
void setNumSlots(byte *pageBuf, int nslots){
    int * loc= (int*)(pageBuf+SLOT_COUNT_OFFSET) ;
    *loc= (int)nslots;
};
int  getNthSlotOffset(int slot, char* pageBuf){
 int* offset= (int*) (pageBuf +8+ slot*SLOT_SIZE);
 return *offset;
};
void setNthSlotOffset(int slot, char* pageBuf,int value){
 int* offset= (int*) (pageBuf +8+ slot*SLOT_SIZE);
 *offset= value;
}
void setNthSlotLength(int slot, char* pageBuf,int length){
 int* len= (int*) (pageBuf +8+ slot*SLOT_SIZE);
 *len= length;
}
int getFreeSpaceOffset(char * pageBuf){
    int* freeSpaceOffset= (int*)(pageBuf);
    return *freeSpaceOffset;
}
void setFreeSpaceOffset(int offset,char * pageBuf){
    int* freeSpaceOffset= (int*)(pageBuf);
    *freeSpaceOffset= offset;
}
int getFreeSpace(char * pageBuf){
int offset = getFreeSpaceOffset(pageBuf);
return offset-8-(getNumSlots(pageBuf)*8);
}
/**
   Opens a paged file, creating one if it doesn't exist, and optionally
   overwriting it.
   Returns 0 on success and a negative error code otherwise.
   If successful, it returns an initialized Table*.
 */
int
Table_Open(char *dbname, Schema *schema, bool overwrite, Table **ptable)
{

    // Initialize PF, create PF file,
    PF_Init();
    // allocate Table structure  and initialize and return via ptable
    // The Table structure only stores the schema. The current functionality
    // does not really need the schema, because we are only concentrating
    // on record storage.
    int file_des;
    if(overwrite) {
        int err_Val= PF_DestroyFile(dbname);
        if(err_Val!=PFE_OK && err_Val!=PFE_UNIX){
            
            checkerr(err_Val);
        }
        err_Val= PF_CreateFile(dbname);
        checkerr(err_Val);
        file_des= PF_OpenFile(dbname);
    }else{
        file_des= PF_OpenFile(dbname);
    }

    if(file_des<0){
        //Error
        exit(file_des);
    }

    Table *table = malloc(sizeof(Table));

    if(table == NULL){
        PF_CloseFile(file_des);
        return -1;
    }

    table->schema = schema;
    table->fd= file_des;
    table->lastPageNum = -1; 
    *ptable = table;
    
    return(PFE_OK);
}

void
Table_Close(Table *tbl) {
    // Unfix any dirty pages, close file.

    int err= PF_CloseFile(tbl->fd);
    if (err < 0) checkerr(err);
    free(tbl);
}


int
Table_Insert(Table *tbl, byte *record, int len, RecId *rid) {
    // Allocate a fresh page if len is not enough for remaining space
    // Get the next free slot on page, and copy record in the free
    // space
    // Update slot and free space index information on top of page.
    int pagenum= tbl->lastPageNum;
    char*pageBuf;
    int err ;
    if(pagenum==-1){
        err=-1;
    }else{
        err= PF_GetThisPage(tbl->fd,pagenum,&pageBuf);
    }

    if(err>=0){
        
        int freeSpace= getFreeSpace(pageBuf);
        if(freeSpace>=len+SLOT_SIZE){
            int newOffset = getFreeSpaceOffset(pageBuf) - len;
            char* dest= pageBuf+newOffset;
            int slot=getNumSlots(pageBuf);
            //copy record
            memcpy(dest,record,len);

            //slot metadata updation
            setNthSlotOffset(slot, pageBuf, newOffset);
            setNthSlotLength(slot, pageBuf, len);
            //page metadata updation 
            setNumSlots(pageBuf,slot+1 );
            setFreeSpaceOffset(newOffset,pageBuf);
            // rid = page number + slot number
            *rid = (pagenum << 16) | slot;

            PF_UnfixPage(tbl->fd, pagenum, TRUE);
            return PFE_OK;
        }
        PF_UnfixPage(tbl->fd,pagenum,FALSE);
    }
            int numpage;
            char * newPageBuff;
            PF_AllocPage(tbl->fd,&numpage,&newPageBuff);
            if (err < 0)
            checkerr(err);

            tbl->lastPageNum=numpage;
            //initialize page metadata
            setNumSlots(newPageBuff,1);
            int newOffset= PF_PAGE_SIZE-len;
            setFreeSpaceOffset(newOffset,newPageBuff);


            char* offsetAddr = newPageBuff+newOffset;
            //store record
            memcpy(offsetAddr,record,len);
            setNthSlotOffset(0,newPageBuff,newOffset);
            setNthSlotLength(0,newPageBuff,len);

            // rid = page number + slot number
            *rid = (numpage << 16) | 0;
        
            PF_UnfixPage(tbl->fd,  numpage, TRUE);

        
            return PFE_OK;

}

#define checkerr(err) {if (err < 0) {PF_PrintError(); exit(EXIT_FAILURE);}}

/*
  Given an rid, fill in the record (but at most maxlen bytes).
  Returns the number of bytes copied.
 */
int
Table_Get(Table *tbl, RecId rid, byte *record, int maxlen) {
    int slot = rid & 0xFFFF;
    int pageNum = rid >> 16;

    // PF_GetThisPage(pageNum)
    // In the page get the slot offset of the record, and
    // memcpy bytes into the record supplied.
    // Unfix the page
    char*pageBuf;
    int err= PF_GetThisPage(tbl->fd, pageNum, &pageBuf);
    if(err<0){
        checkerr(err);
    }
    int offset =getNthSlotOffset(slot, pageBuf);
    int len = getLen(slot, pageBuf);
    if(len > maxlen) {
    PF_UnfixPage(tbl->fd, pageNum, FALSE);
        return PFE_NOBUF; 

    }
    memcpy(record, pageBuf+offset, len);
    PF_UnfixPage(tbl->fd, pageNum, FALSE);

    return len; // return size of record
}

void
Table_Scan(Table *tbl, void *callbackObj, ReadFunc callbackfn) {

    // For each page obtained using PF_GetFirstPage and PF_GetNextPage
    //    for each record in that page,
    //          callbackfn(callbackObj, rid, record, recordLen)
    int pagenum;
    char * pagebuf;
    int err = PF_GetFirstPage(tbl->fd,&pagenum,&pagebuf);
    if(err<0){
        return ;
    }
    while(err == PFE_OK){
        int numslots= getNumSlots(pagebuf);
        for(int slot= 0;slot<numslots;slot++){
                int offset0= getNthSlotOffset(slot,pagebuf);
                int length=getLen(slot,pagebuf);
                int rid0= pagenum<<16 |slot;
                char* record= (char *)(pagebuf+offset0);
                callbackfn(callbackObj,rid0,record,length);
        }
        PF_UnfixPage(tbl->fd,pagenum,0);
        err= PF_GetNextPage(tbl->fd,&pagenum,&pagebuf);
        if(err<0){
            return ;
        }
    }

}


