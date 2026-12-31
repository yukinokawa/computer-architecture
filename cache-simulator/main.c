#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <float.h>
#include <limits.h>

#define NUM_CACHE 7
#define NUM_BLOCK 5
#define NUM_ASSOC 4
#define NUM_ROWS 8   /* 2 * NUM_ASSOC (I-cache rows + D-cache rows) */
#define NUM_COLS 35  /* NUM_CACHE * NUM_BLOCK */

#define MAX_ASSOC 8
#define MAX_SETS  8192  /* max sets = 65536 / (8 * 1) */

static const int CACHE_SIZES[NUM_CACHE] = {1024, 2048, 4096, 8192, 16384, 32768, 65536};
static const int BLOCK_SIZES[NUM_BLOCK] = {8, 16, 32, 64, 128};
static const int ASSOC_LIST[NUM_ASSOC]  = {1, 2, 4, 8};

/* ========================================================================= */
/*  LRU cache structures                                                     */
/* ========================================================================= */
struct Block_LRU {
    unsigned long tag[MAX_ASSOC];
    char          valid[MAX_ASSOC];
    char          write_back[MAX_ASSOC];
    unsigned long lru_time[MAX_ASSOC];
};
static struct Block_LRU icah_lru[MAX_SETS];
static struct Block_LRU dcah_lru[MAX_SETS];

/* ========================================================================= */
/*  FIFO cache structures                                                    */
/* ========================================================================= */
struct Block_FIFO {
    unsigned long tag[MAX_ASSOC];
    char          valid[MAX_ASSOC];
    char          write_back[MAX_ASSOC];
};
static struct Block_FIFO icah_fifo[MAX_SETS];
static struct Block_FIFO dcah_fifo[MAX_SETS];
static int icah_fifo_ptr[MAX_SETS];
static int dcah_fifo_ptr[MAX_SETS];

/* ========================================================================= */
/*  LFU (Least Frequently Used + LRU tiebreak) cache structures              */
/* ========================================================================= */
struct Block_LFU {
    unsigned long tag[MAX_ASSOC];
    char          valid[MAX_ASSOC];
    char          write_back[MAX_ASSOC];
    unsigned long lru_time[MAX_ASSOC];
    int           freq[MAX_ASSOC];
};
static struct Block_LFU icah_lfu[MAX_SETS];
static struct Block_LFU dcah_lfu[MAX_SETS];

/* ========================================================================= */
/*  Function prototypes                                                      */
/* ========================================================================= */
static void simulate_lru  (int *type, unsigned long *addr, int length,
                        double miss[NUM_ROWS][NUM_COLS],
                        int writes[NUM_ROWS][NUM_COLS],
                        int i_totals[NUM_ROWS][NUM_COLS],
                        int d_totals[NUM_ROWS][NUM_COLS]);

static void simulate_fifo (int *type, unsigned long *addr, int length,
                        double miss[NUM_ROWS][NUM_COLS],
                        int writes[NUM_ROWS][NUM_COLS],
                        int i_totals[NUM_ROWS][NUM_COLS],
                        int d_totals[NUM_ROWS][NUM_COLS]);

static void simulate_lfu  (int *type, unsigned long *addr, int length,
                        double miss[NUM_ROWS][NUM_COLS],
                        int writes[NUM_ROWS][NUM_COLS],
                        int i_totals[NUM_ROWS][NUM_COLS],
                        int d_totals[NUM_ROWS][NUM_COLS]);

static const char *assoc_label(int ai);

static void print_wide_sep(void);

static void print_results(const char *label,
                        const double miss[NUM_ROWS][NUM_COLS],
                        const int writes[NUM_ROWS][NUM_COLS]);

static void read_trace(const char *path,
                        int **ptype, unsigned long **paddr, int *plen);

static void print_cache_state(const char *policy,
                        int is_icache, int index, int assoc) __attribute__((unused));
                        
/* ========================================================================= */
/*  usage                                                                    */
/* ========================================================================= */
static void usage(const char *prog) {
    fprintf(stderr,
            "Usage: %s <policy> <trace_file>\n"
            "  <policy>        FIFO, LRU, or LFU (case-insensitive)\n"
            "  <trace_file>    input trace in .din/.txt format\n"
            "  Example (FIFO):  %s FIFO trace.txt\n"
            "  Example (LRU):   %s LRU trace.txt\n"
            "  Example (LFU):   %s LFU trace.txt\n",
            prog, prog, prog, prog);
    exit(1);
}

/* ========================================================================= */
/*  read_trace – parse the trace file                                        */
/* ========================================================================= */
static void read_trace(const char *path, int **ptype, unsigned long **paddr, int *plen) {
    FILE *fp = fopen(path, "r");
    if (!fp) {
        fprintf(stderr, "Error: cannot open trace file '%s'\n", path);
        exit(1);
    }

    int capacity = 4096;
    int length   = 0;
    int *type          = (int *)malloc(capacity * sizeof(int));
    unsigned long *addr = (unsigned long *)malloc(capacity * sizeof(unsigned long));

    int ts, lbl;
    unsigned long a;
    while (fscanf(fp, "%d %d %lx", &ts, &lbl, &a) == 3) {
        if (length >= capacity) {
            capacity *= 2;
            type = (int *)realloc(type, capacity * sizeof(int));
            addr = (unsigned long *)realloc(addr, capacity * sizeof(unsigned long));
        }
        type[length] = lbl;
        addr[length] = a;
        length++;
    }

    fclose(fp);
    *ptype = type;
    *paddr = addr;
    *plen  = length;
}

/* ========================================================================= */
/*  simulate_lru                                                             */
/* ========================================================================= */
static void simulate_lru(int *type, unsigned long *addr, int length,
                         double miss[NUM_ROWS][NUM_COLS],
                         int writes[NUM_ROWS][NUM_COLS],
                         int i_totals[NUM_ROWS][NUM_COLS],
                         int d_totals[NUM_ROWS][NUM_COLS])
{
    int assoc_idx, block_idx, cache_idx;

    for (assoc_idx = 0; assoc_idx < NUM_ASSOC; assoc_idx++) {
        int assoc = ASSOC_LIST[assoc_idx];
        int irow = assoc_idx;
        int drow = NUM_ASSOC + assoc_idx;

        for (block_idx = 0; block_idx < NUM_BLOCK; block_idx++) {
            int block_size = BLOCK_SIZES[block_idx];

            for (cache_idx = 0; cache_idx < NUM_CACHE; cache_idx++) {
                int cache_size = CACHE_SIZES[cache_idx];
                int num_sets = cache_size / (block_size * assoc);
                int col = block_idx * NUM_CACHE + cache_idx;
                int i_total = 0, d_total = 0;
                int i_miss = 0, d_miss = 0;
                int d_write_back = 0;
                unsigned long clock = 0;
                int n;

                memset(icah_lru, 0, num_sets * sizeof(icah_lru[0]));
                memset(dcah_lru, 0, num_sets * sizeof(dcah_lru[0]));

                for (n = 0; n < length; n++) {
                    unsigned long block_addr = addr[n] / (unsigned long)block_size;
                    int set_index = (int)(block_addr % (unsigned long)num_sets);
                    unsigned long tag = block_addr / (unsigned long)num_sets;
                    int is_inst = (type[n] == 2);
                    int is_write = (type[n] == 1);
                    struct Block_LRU *cache_set = is_inst ? &icah_lru[set_index] : &dcah_lru[set_index];
                    int hit = -1;
                    int way;

                    clock++;
                    if (is_inst)
                        i_total++;
                    else
                        d_total++;

                    for (way = 0; way < assoc; way++) {
                        if (cache_set->valid[way] && cache_set->tag[way] == tag) {
                            hit = way;
                            break;
                        }
                    }

                    if (hit >= 0) {
                        cache_set->lru_time[hit] = clock;
                        if (!is_inst && is_write)
                            cache_set->write_back[hit] = 1;
                        continue;
                    }

                    if (is_inst)
                        i_miss++;
                    else
                        d_miss++;

                    int victim = -1;
                    for (way = 0; way < assoc; way++) {
                        if (!cache_set->valid[way]) {
                            victim = way;
                            break;
                        }
                    }

                    if (victim < 0) {
                        unsigned long oldest = cache_set->lru_time[0];
                        victim = 0;
                        for (way = 1; way < assoc; way++) {
                            if (cache_set->lru_time[way] < oldest) {
                                oldest = cache_set->lru_time[way];
                                victim = way;
                            }
                        }
                    }

                    if (!is_inst && cache_set->valid[victim] && cache_set->write_back[victim])
                        d_write_back++;

                    cache_set->valid[victim] = 1;
                    cache_set->tag[victim] = tag;
                    cache_set->write_back[victim] = (!is_inst && is_write) ? 1 : 0;
                    cache_set->lru_time[victim] = clock;
                }

                i_totals[irow][col] = i_total;
                d_totals[drow][col] = d_total;
                miss[irow][col] = i_total ? (double)i_miss / (double)i_total : 0.0;
                miss[drow][col] = d_total ? (double)d_miss / (double)d_total : 0.0;
                writes[irow][col] = 0;
                writes[drow][col] = d_write_back;
            }
        }
    }
}

/* ========================================================================= */
/*  simulate_fifo                                                            */
/* ========================================================================= */
static void simulate_fifo(int *type, unsigned long *addr, int length,
                          double miss[NUM_ROWS][NUM_COLS],
                          int writes[NUM_ROWS][NUM_COLS],
                          int i_totals[NUM_ROWS][NUM_COLS],
                          int d_totals[NUM_ROWS][NUM_COLS])
{
    int assoc_idx, block_idx, cache_idx;

    for (assoc_idx = 0; assoc_idx < NUM_ASSOC; assoc_idx++) {
        int assoc = ASSOC_LIST[assoc_idx];
        int irow = assoc_idx;
        int drow = NUM_ASSOC + assoc_idx;

        for (block_idx = 0; block_idx < NUM_BLOCK; block_idx++) {
            int block_size = BLOCK_SIZES[block_idx];

            for (cache_idx = 0; cache_idx < NUM_CACHE; cache_idx++) {
                int cache_size = CACHE_SIZES[cache_idx];
                int num_sets = cache_size / (block_size * assoc);
                int col = block_idx * NUM_CACHE + cache_idx;
                int i_total = 0, d_total = 0;
                int i_miss = 0, d_miss = 0;
                int d_write_back = 0;
                int n;

                memset(icah_fifo, 0, num_sets * sizeof(icah_fifo[0]));
                memset(dcah_fifo, 0, num_sets * sizeof(dcah_fifo[0]));
                memset(icah_fifo_ptr, 0, num_sets * sizeof(icah_fifo_ptr[0]));
                memset(dcah_fifo_ptr, 0, num_sets * sizeof(dcah_fifo_ptr[0]));

                for (n = 0; n < length; n++) {
                    unsigned long block_addr = addr[n] / (unsigned long)block_size;
                    int set_index = (int)(block_addr % (unsigned long)num_sets);
                    unsigned long tag = block_addr / (unsigned long)num_sets;
                    int is_inst = (type[n] == 2);
                    int is_write = (type[n] == 1);
                    struct Block_FIFO *cache_set = is_inst ? &icah_fifo[set_index] : &dcah_fifo[set_index];
                    int *fifo_ptr = is_inst ? icah_fifo_ptr : dcah_fifo_ptr;
                    int hit = -1;
                    int way;

                    if (is_inst)
                        i_total++;
                    else
                        d_total++;

                    for (way = 0; way < assoc; way++) {
                        if (cache_set->valid[way] && cache_set->tag[way] == tag) {
                            hit = way;
                            break;
                        }
                    }

                    if (hit >= 0) {
                        if (!is_inst && is_write)
                            cache_set->write_back[hit] = 1;
                        continue;
                    }

                    if (is_inst)
                        i_miss++;
                    else
                        d_miss++;

                    int victim = fifo_ptr[set_index];
                    if (!is_inst && cache_set->valid[victim] && cache_set->write_back[victim])
                        d_write_back++;

                    cache_set->valid[victim] = 1;
                    cache_set->tag[victim] = tag;
                    cache_set->write_back[victim] = (!is_inst && is_write) ? 1 : 0;
                    fifo_ptr[set_index] = (fifo_ptr[set_index] + 1) % assoc;
                }

                i_totals[irow][col] = i_total;
                d_totals[drow][col] = d_total;
                miss[irow][col] = i_total ? (double)i_miss / (double)i_total : 0.0;
                miss[drow][col] = d_total ? (double)d_miss / (double)d_total : 0.0;
                writes[irow][col] = 0;
                writes[drow][col] = d_write_back;
            }
        }
    }
}

/* ========================================================================= */
/*  simulate_lfu                                                             */
/* ========================================================================= */
static void simulate_lfu(int *type, unsigned long *addr, int length,
                         double miss[NUM_ROWS][NUM_COLS],
                         int writes[NUM_ROWS][NUM_COLS],
                         int i_totals[NUM_ROWS][NUM_COLS],
                         int d_totals[NUM_ROWS][NUM_COLS])
{
    int assoc_idx, block_idx, cache_idx;

    for (assoc_idx = 0; assoc_idx < NUM_ASSOC; assoc_idx++) {
        int assoc = ASSOC_LIST[assoc_idx];
        int irow = assoc_idx;
        int drow = NUM_ASSOC + assoc_idx;

        for (block_idx = 0; block_idx < NUM_BLOCK; block_idx++) {
            int block_size = BLOCK_SIZES[block_idx];

            for (cache_idx = 0; cache_idx < NUM_CACHE; cache_idx++) {
                int cache_size = CACHE_SIZES[cache_idx];
                int num_sets = cache_size / (block_size * assoc);
                int col = block_idx * NUM_CACHE + cache_idx;
                int i_total = 0, d_total = 0;
                int i_miss = 0, d_miss = 0;
                int d_write_back = 0;
                unsigned long clock = 0;
                int n;

                memset(icah_lfu, 0, num_sets * sizeof(icah_lfu[0]));
                memset(dcah_lfu, 0, num_sets * sizeof(dcah_lfu[0]));

                for (n = 0; n < length; n++) {
                    unsigned long block_addr = addr[n] / (unsigned long)block_size;
                    int set_index = (int)(block_addr % (unsigned long)num_sets);
                    unsigned long tag = block_addr / (unsigned long)num_sets;
                    int is_inst = (type[n] == 2);
                    int is_write = (type[n] == 1);
                    struct Block_LFU *cache_set = is_inst ? &icah_lfu[set_index] : &dcah_lfu[set_index];
                    int hit = -1;
                    int way;

                    clock++;
                    if (is_inst)
                        i_total++;
                    else
                        d_total++;

                    for (way = 0; way < assoc; way++) {
                        if (cache_set->valid[way] && cache_set->tag[way] == tag) {
                            hit = way;
                            break;
                        }
                    }

                    if (hit >= 0) {
                        cache_set->freq[hit]++;
                        cache_set->lru_time[hit] = clock;
                        if (!is_inst && is_write)
                            cache_set->write_back[hit] = 1;
                        continue;
                    }

                    if (is_inst)
                        i_miss++;
                    else
                        d_miss++;

                    int victim = -1;
                    for (way = 0; way < assoc; way++) {
                        if (!cache_set->valid[way]) {
                            victim = way;
                            break;
                        }
                    }

                    if (victim < 0) {
                        int min_freq = cache_set->freq[0];
                        unsigned long oldest = cache_set->lru_time[0];
                        victim = 0;
                        for (way = 1; way < assoc; way++) {
                            if (cache_set->freq[way] < min_freq ||
                                (cache_set->freq[way] == min_freq && cache_set->lru_time[way] < oldest)) {
                                min_freq = cache_set->freq[way];
                                oldest = cache_set->lru_time[way];
                                victim = way;
                            }
                        }
                    }

                    if (!is_inst && cache_set->valid[victim] && cache_set->write_back[victim])
                        d_write_back++;

                    cache_set->valid[victim] = 1;
                    cache_set->tag[victim] = tag;
                    cache_set->write_back[victim] = (!is_inst && is_write) ? 1 : 0;
                    cache_set->lru_time[victim] = clock;
                    cache_set->freq[victim] = 1;
                }

                i_totals[irow][col] = i_total;
                d_totals[drow][col] = d_total;
                miss[irow][col] = i_total ? (double)i_miss / (double)i_total : 0.0;
                miss[drow][col] = d_total ? (double)d_miss / (double)d_total : 0.0;
                writes[irow][col] = 0;
                writes[drow][col] = d_write_back;
            }
        }
    }
}

/* ========================================================================= */
/*  Table-formatted output helpers (combined wide table)                     */
/* ========================================================================= */
/* Separator:  +---------+--------+...+--------++--------+...+--------+      */
static void print_wide_sep(void) {
    int bi, ci;
    printf("+---------+");
    for (bi = 0; bi < NUM_BLOCK; bi++) {
        if (bi > 0) printf("+");          /* extra + between groups → ++ */
        for (ci = 0; ci < NUM_CACHE; ci++)
            printf("--------+");
    }
    printf("\n");
}

static const char *assoc_label(int ai) {
    static const char *labels[] = {"Direct", "2  Way", "4  Way", "8  Way"};
    return labels[ai];
}

/* ========================================================================= */
/*  print_results – one combined table per section                           */
/*  Block-size groups separated by || (double pipe).                         */
/* ========================================================================= */
static void print_results(const char *label,
                        const double miss[NUM_ROWS][NUM_COLS],
                        const int writes[NUM_ROWS][NUM_COLS]) {
    int bi, ai, ci, ct;
    char buf[16];
    int gw = NUM_CACHE * 9;   /* chars per block-size group (7 cols × 9) */

    /* ---- Miss Rate ---- */
    printf("\nMissRate\n");

    for (ct = 0; ct < 2; ct++) {
        int row_off = ct * NUM_ASSOC;
        const char *cname = ct == 0 ? "I cache" : "D cache";

        print_wide_sep();

        /* block-size names spanning each group */
        printf("|         |");
        for (bi = 0; bi < NUM_BLOCK; bi++) {
            if (bi > 0) printf("|");
            sprintf(buf, " %s/%d", label, BLOCK_SIZES[bi]);
            printf("%-*s|", gw - 1, buf);
        }
        printf("\n");

        /* cache-size numbers */
        printf("| %-7s |", cname);
        for (bi = 0; bi < NUM_BLOCK; bi++) {
            if (bi > 0) printf("|");
            for (ci = 0; ci < NUM_CACHE; ci++)
                printf(" %6d |", CACHE_SIZES[ci]);
        }
        printf("\n");

        print_wide_sep();

        /* data rows */
        for (ai = 0; ai < NUM_ASSOC; ai++) {
            printf("| %-7s |", assoc_label(ai));
            for (bi = 0; bi < NUM_BLOCK; bi++) {
                if (bi > 0) printf("|");
                for (ci = 0; ci < NUM_CACHE; ci++)
                    printf(" %6.4f |", miss[row_off + ai][bi * NUM_CACHE + ci]);
            }
            printf("\n");
        }

        print_wide_sep();
        printf("\n");
    }

    printf("Write-back Count\n");

    for (ct = 0; ct < 2; ct++) {
        int row_off = ct * NUM_ASSOC;
        const char *cname = ct == 0 ? "I cache" : "D cache";

        print_wide_sep();

        printf("|         |");
        for (bi = 0; bi < NUM_BLOCK; bi++) {
            if (bi > 0) printf("|");
            sprintf(buf, " %s/%d", label, BLOCK_SIZES[bi]);
            printf("%-*s|", gw - 1, buf);
        }
        printf("\n");

        printf("| %-7s |", cname);
        for (bi = 0; bi < NUM_BLOCK; bi++) {
            if (bi > 0) printf("|");
            for (ci = 0; ci < NUM_CACHE; ci++)
                printf(" %6d |", CACHE_SIZES[ci]);
        }
        printf("\n");

        print_wide_sep();

        for (ai = 0; ai < NUM_ASSOC; ai++) {
            printf("| %-7s |", assoc_label(ai));
            for (bi = 0; bi < NUM_BLOCK; bi++) {
                if (bi > 0) printf("|");
                for (ci = 0; ci < NUM_CACHE; ci++)
                    printf(" %6d |", writes[row_off + ai][bi * NUM_CACHE + ci]);
            }
            printf("\n");
        }

        print_wide_sep();
        printf("\n");
    }
}

/* ========================================================================= */
/*  print_cache_state – debug helper for LRU / FIFO / LFU                    */
/* ========================================================================= */
static void print_cache_state(const char *policy,
                        int is_icache, int index, int assoc) {
    printf("\n[Cache State Dump] Policy=%s | %s | index=%d | assoc=%d\n",
           policy,
           is_icache ? "I-Cache" : "D-Cache",
           index, assoc);

    if (strcmp(policy, "LRU") == 0 || strcmp(policy, "lru") == 0) {
        struct Block_LRU *cache = is_icache ? icah_lru : dcah_lru;
        for (int i = 0; i < assoc; i++) {
            printf("  Way %-2d | valid=%d  tag=%lu  write_back=%d\n",
                   i, cache[index].valid[i], cache[index].tag[i], cache[index].write_back[i]);
        }
    } else if (strcmp(policy, "FIFO") == 0 || strcmp(policy, "fifo") == 0) {
        struct Block_FIFO *cache = is_icache ? icah_fifo : dcah_fifo;
        int *ptr = is_icache ? icah_fifo_ptr : dcah_fifo_ptr;
        printf("  FIFO pointer = %d\n", ptr[index]);
        for (int i = 0; i < assoc; i++) {
            printf("  Way %-2d | valid=%d  tag=%lu  write_back=%d\n",
                   i, cache[index].valid[i], cache[index].tag[i], cache[index].write_back[i]);
        }
    } else if (strcmp(policy, "LFU") == 0 || strcmp(policy, "lfu") == 0) {
        struct Block_LFU *cache = is_icache ? icah_lfu : dcah_lfu;
        for (int i = 0; i < assoc; i++) {
            printf("  Way %-2d | valid=%d  tag=%lu  write_back=%d  freq=%d  lru_time=%lu\n",
                   i, cache[index].valid[i], cache[index].tag[i],
                   cache[index].write_back[i], cache[index].freq[i], cache[index].lru_time[i]);
        }
    } else {
        printf("  Unsupported policy: %s\n", policy);
    }

    printf("\n");
}

/* ========================================================================= */
/*  main                                                                     */
/* ========================================================================= */
int main(int argc, char *argv[]) {
    if (argc < 3 || (argc > 3 && argc < 7) || argc > 7)
        usage(argv[0]);

    int policy = 0;

    char *trace_file = NULL;

    if (!strcasecmp(argv[1], "FIFO")) {
        if (argc != 3) usage(argv[0]);
        policy = 1;
        trace_file = argv[2];
    }
    else if (!strcasecmp(argv[1], "LRU")) {
        if (argc != 3) usage(argv[0]);
        policy = 0;
        trace_file = argv[2];
    }
    else if (!strcasecmp(argv[1], "LFU")) {
        if (argc != 3) usage(argv[0]);
        policy = 3;
        trace_file = argv[2];
    }
    else {
        usage(argv[0]);
    }

    int *type = NULL;
    unsigned long *addr = NULL;
    int length = 0;

    printf("Reading trace file: %s\n", trace_file);
    read_trace(trace_file, &type, &addr, &length);
    printf("Trace contains %d memory accesses.\n", length);

    if (policy == 0) {
        printf("Simulating LRU policy...\n");
        double miss[NUM_ROWS][NUM_COLS] = {{0}};
        int writes[NUM_ROWS][NUM_COLS]  = {{0}};
        int i_tot[NUM_ROWS][NUM_COLS]   = {{0}};
        int d_tot[NUM_ROWS][NUM_COLS]   = {{0}};

        simulate_lru(type, addr, length, miss, writes, i_tot, d_tot);
        print_results("LRU", miss, writes);
    }

    else if (policy == 1) {
        printf("Simulating FIFO policy...\n");
        double miss[NUM_ROWS][NUM_COLS] = {{0}};
        int writes[NUM_ROWS][NUM_COLS]  = {{0}};
        int i_tot[NUM_ROWS][NUM_COLS]   = {{0}};
        int d_tot[NUM_ROWS][NUM_COLS]   = {{0}};

        simulate_fifo(type, addr, length, miss, writes, i_tot, d_tot);
        print_results("FIFO", miss, writes);
    }

    else if (policy == 3) {
        printf("Simulating LFU policy...\n");
        double miss[NUM_ROWS][NUM_COLS] = {{0}};
        int writes[NUM_ROWS][NUM_COLS]  = {{0}};
        int i_tot[NUM_ROWS][NUM_COLS]   = {{0}};
        int d_tot[NUM_ROWS][NUM_COLS]   = {{0}};

        simulate_lfu(type, addr, length, miss, writes, i_tot, d_tot);
        print_results("LFU", miss, writes);
    }

    else {
        printf("Wrong policy...\n");
    }

    free(type);
    free(addr);
    return 0;
}
