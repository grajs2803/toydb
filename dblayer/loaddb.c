#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <ctype.h>
#include "codec.h"
#include "../pflayer/pf.h"
#include "../amlayer/am.h"
#include "tbl.h"
#include "util.h"

#define checkerr(err)        \
    {                        \
        if (err < 0)         \
        {                    \
            PF_PrintError(); \
            exit(1);         \
        }                    \
    }

#define MAX_PAGE_SIZE 4000

#define DB_NAME "data.db"
#define INDEX_NAME "data.db.0"
#define CSV_NAME "data.csv"

/*
Takes a schema, and an array of strings (fields), and uses the functionality
in codec.c to convert strings into compact binary representations
 */
int encode(Schema *sch, char **fields, byte *record, int spaceLeft)
{
    // for each field
    //    switch corresponding schema type is
    //        VARCHAR : EncodeCString
    //        INT : EncodeInt
    //        LONG: EncodeLong
    // return the total number of bytes encoded into record
    ColumnDesc **iter = sch->columns;
    int i = 0;
    int length = 0, currVal = 0;
     for (int i = 0; i < sch->numColumns && spaceLeft > 0; i++) {
        switch ((iter[i])->type)
        {
        case 1:
            currVal = EncodeCString(fields[i], record + length, spaceLeft);
            break;
        case 2:
        {
            int val = atoi(fields[i]);
            currVal = EncodeInt(val, record + length);
            break;
        }
        case 3:
        {
            long val = atol(fields[i]);
            currVal = EncodeLong(val, record + length);
            break;
        }
        case 4:
        {
            short val = atoi(fields[i]);
            currVal = EncodeShort(val, record + length);
            break;
        }
        default:
            return -1;
        }
        length += currVal;
        spaceLeft -= currVal;
    }
    return length;
}

Schema *
loadCSV()
{
    // Open csv file, parse schema
    FILE *fp = fopen(CSV_NAME, "r");
    if (!fp)
    {
        perror("data.csv could not be opened");
        exit(EXIT_FAILURE);
    }

    char buf[MAX_LINE_LEN];
    char *line = fgets(buf, MAX_LINE_LEN, fp);
    if (line == NULL)
    {
        fprintf(stderr, "Unable to read data.csv\n");
        exit(EXIT_FAILURE);
    }

    // Open main db file
    Schema *sch = parseSchema(line);
    Table *tbl;

    int err = Table_Open(DB_NAME, sch, 1, &tbl);
    if (err < 0)
        checkerr(err);

    // index schema
    Schema *index_schema = malloc(sizeof(Schema));

    if (index_schema == NULL)
    {
        Table_Close(tbl);
        fclose(fp);
        exit(EXIT_FAILURE);
    }
    index_schema->numColumns = 2;
    index_schema->columns = malloc(sizeof(ColumnDesc *) * 2);
    if (index_schema->columns == NULL)
    {
        free(index_schema);
        Table_Close(tbl);
        fclose(fp);
        exit(EXIT_FAILURE);
    }
    index_schema->columns[0] = malloc(sizeof(ColumnDesc));
    index_schema->columns[1] = malloc(sizeof(ColumnDesc));
    if (index_schema->columns[0] == NULL || index_schema->columns[1] == NULL)
    {

        free(index_schema->columns[0]);
        free(index_schema->columns[1]);
        free(index_schema->columns);

        Table_Close(tbl);
        fclose(fp);
        exit(EXIT_FAILURE);
    }
    index_schema->columns[0]->name = strdup("Population");
    index_schema->columns[0]->type = INT;
    index_schema->columns[1]->name = strdup("RecId");
    index_schema->columns[1]->type = INT;

    // index table
    Table *index_tbl;
    err = Table_Open(INDEX_NAME, index_schema, 1, &index_tbl);
    if (err < 0)
    {
        Table_Close(tbl);
        fclose(fp);
        checkerr(err);
    }

    char *tokens[MAX_TOKENS];
    char record[MAX_PAGE_SIZE];

    while ((line = fgets(buf, MAX_LINE_LEN, fp)) != NULL)
    {
        int n = split(line, ",", tokens);
        assert(n == sch->numColumns);

        // table record
        int len = encode(sch, tokens, record, sizeof(record));

        RecId rid;
        err = Table_Insert(tbl, record, len, &rid); // inserting into table
        if (err < 0)
        {
            checkerr(err);
        }

        // Indexing on the population column
        int popIdx = -1;
        for (int i = 0; i < sch->numColumns; i++)
        {
            if (stricmp(sch->columns[i]->name, "Population") == 0)
            {
                popIdx = i;
                break;
            }
        }
        assert(popIdx >= 0);
        int population = atoi(tokens[popIdx]);
        // Use the population field as the field to index on
        char indexRec[sizeof(int) + sizeof(RecId)];
        memcpy(indexRec, &population, sizeof(population));
        memcpy(indexRec + sizeof(population), &rid, sizeof(RecId));

        RecId index_rid;
        err = Table_Insert(index_tbl, indexRec, sizeof(indexRec), &index_rid);

        if (err < 0)
            checkerr(err);
    }
    fclose(fp);
    Table_Close(tbl);
    Table_Close(index_tbl);
    return sch;
}

int main()
{
    PF_Init();
    loadCSV();
}
