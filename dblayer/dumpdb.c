#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include "codec.h"
#include "tbl.h"
#include "util.h"
#include "../pflayer/pf.h"
#include "../amlayer/am.h"

#define checkerr(err){  if (err < 0)  {  PF_PrintError(); exit(1);} }

void printRow(void *callbackObj, RecId rid, byte *row, int len)
{
    Schema *schema = (Schema *)callbackObj;
    byte *cursor = row;
    printf("%d | ", rid);
    for (int i = 0; i < schema->numColumns; i++)
    {
        ColumnDesc *col = schema->columns[i];
        switch (col->type)
        {
        case INT:
        {
            int val = DecodeInt(cursor);
            printf("%d", val);
            cursor += sizeof(val);
            break;
        }
        case LONG:
        {
            long val = DecodeLong(cursor);
            printf("%ld", val);
            cursor += sizeof(val);
            break;
        }
        case SHORT:
        {
            short val = DecodeShort(cursor);
            printf("%hd", val);
            cursor += sizeof(val);
            break;
        }
        case VARCHAR:
        {
            int encodedLen = DecodeShort(cursor);
            char val[encodedLen + 1];
            int strlen = DecodeCString(cursor, val, sizeof(val));
            printf("%s", val);
            cursor += sizeof(short)+encodedLen;
            break;
        }
        default:
        {
            fprintf(stderr, "Unknown column type\n");
            return;
        }
        }
        if (i != schema->numColumns - 1)
            printf(" | ");
    }
    printf("\n");
}

#define DB_NAME "data.db"
#define INDEX_NAME "data.db.0"

void index_scan(Table *tbl, Schema *schema, int indexFD, int op, int value)
{

    int pageNum = -1;
    char *pageBuff;
    int err;
    while ((err = PF_GetNextPage(indexFD, &pageNum, &pageBuff)) != PFE_EOF)
    {
        if (err < 0)
        {
            checkerr(err);
        }
        int numSlots = getNumSlots(pageBuff);
        for (int slot = 0; slot < numSlots; slot++)
        {
            int offset = getNthSlotOffset(slot, pageBuff);
            if (offset < 0)
                continue;

            int len = getLen(slot, (byte *)pageBuff);

            if (len != (sizeof(int) + sizeof(RecId)))
            {
                continue;
            }

            char *indexEntry = pageBuff + offset;
            int population = *(int *)indexEntry;
            RecId rid = *(RecId *)(indexEntry + sizeof(int));
            int match = 0;
            switch (op)
            {
            case EQUAL:
                match = (population == value);
                break;

            case LESS_THAN:
                match = (population < value);
                break;

            case LESS_THAN_EQUAL:
                match = (population <= value);
                break;

            case GREATER_THAN:
                match = (population > value);
                break;

            case GREATER_THAN_EQUAL:
                match = (population >= value);
                break;

            default:
                fprintf(stderr, "Invalid index operator\n");
                PF_UnfixPage(indexFD, pageNum, FALSE);
                return;
            }
            if (!match)
                continue;
            byte recordBuff[PF_PAGE_SIZE];
            int recordLen = Table_Get(tbl, rid, recordBuff, sizeof(recordBuff));
            if (recordLen < 0)
                checkerr(recordLen);

            printRow(schema, rid, recordBuff, recordLen);
        }
        err = PF_UnfixPage(indexFD, pageNum, FALSE);

        if (err < 0)
            checkerr(err);
    }
}

int main(int argc, char **argv)
{
    char *schemaTxt = "Country:varchar,Capital:varchar,Population:int";
    Schema *schema = parseSchema(schemaTxt);
    Table *tbl;

    int err = Table_Open(DB_NAME, schema, 0, &tbl);
    if (err < 0)
        checkerr(err);
    if (argc == 2 && *(argv[1]) == 's')
    {

        //  invoke Table_Scan with printRow, which will be invoked for each row in the table.
        Table_Scan(tbl, schema, printRow);
    }
    else
    {
        // index scan by default
        int indexFD = PF_OpenFile(INDEX_NAME);
        checkerr(indexFD);

        // Ask for populations less than 100000, then more than 100000. Together they should
        // yield the complete database.
        index_scan(tbl, schema, indexFD, LESS_THAN_EQUAL, 100000);
        index_scan(tbl, schema, indexFD, GREATER_THAN, 100000);
        PF_CloseFile(indexFD);
    }
    Table_Close(tbl);
}
