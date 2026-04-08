#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

/* =========================================================
 * PRODUCT STRUCTURE
 * ========================================================= */
struct product {
    char   id[20];
    char   name[100];
    long   ean;          /* EAN-13 barcode                        */
    int    buy_price;    /* Purchase price WITHOUT VAT (Kč)       */
    int    sell_price;   /* Selling  price WITHOUT VAT (Kč)       */
    int    quantity;     /* Number of pieces in stock             */
    char   currency[10]; /* e.g. CZK, USD, EUR                   */
    int    dph_level;    /* VAT rate in % – typically 0, 10, 21   */
};

/* =========================================================
 * GLOBALS
 * ========================================================= */
#define DEFAULT_CAPACITY  16
#define CSV_FILE          "warehouse.csv"

static struct product *products  = NULL;   /* dynamic array        */
static int             count     = 0;      /* current number       */
static int             capacity  = 0;      /* allocated slots      */
static int             maxQuantity = 15000;
static int             totalQuantity = 0;

/* =========================================================
 * HELPERS
 * ========================================================= */
static char *to_uppercase(const char *str) {
    if (!str) return NULL;
    size_t len = strlen(str);
    char *r = malloc(len + 1);
    if (!r) return NULL;
    for (size_t i = 0; i < len; i++)
        r[i] = toupper((unsigned char)str[i]);
    r[len] = '\0';
    return r;
}

static int count_total_quantity(void) {
    int total = 0;
    for (int i = 0; i < count; i++)
        total += products[i].quantity;
    return total;
}

/* Grow the dynamic array by one slot (doubles when needed) */
static int ensure_capacity(void) {
    if (count < capacity) return 1;
    int new_cap = capacity == 0 ? DEFAULT_CAPACITY : capacity * 2;
    struct product *tmp = realloc(products, new_cap * sizeof(struct product));
    if (!tmp) {
        fprintf(stderr, "realloc failed – out of memory!\n");
        return 0;
    }
    products = tmp;
    capacity = new_cap;
    return 1;
}

/* Find product index by ID; returns -1 if not found */
static int find_by_id(const char *id) {
    for (int i = 0; i < count; i++)
        if (strcmp(products[i].id, id) == 0)
            return i;
    return -1;
}

/* =========================================================
 * CSV PERSISTENCE
 * ========================================================= */

/* Escape a string for CSV (wrap in quotes, double internal quotes) */
static void csv_write_field(FILE *f, const char *s) {
    fputc('"', f);
    for (; *s; s++) {
        if (*s == '"') fputc('"', f);
        fputc(*s, f);
    }
    fputc('"', f);
}

/* Read one CSV field from *p; advances *p past the separator.
   Returns pointer to a static buffer – copy before reuse. */
static char *csv_read_field(char **p) {
    static char buf[256];
    int  bi = 0;
    char *s = *p;

    if (*s == '"') {
        s++; /* skip opening quote */
        while (*s) {
            if (*s == '"') {
                s++;
                if (*s == '"') { buf[bi++] = '"'; s++; }
                else break;
            } else {
                buf[bi++] = *s++;
            }
        }
        if (*s == ',') s++;
    } else {
        while (*s && *s != ',' && *s != '\n' && *s != '\r')
            buf[bi++] = *s++;
        if (*s == ',') s++;
    }
    buf[bi] = '\0';
    *p = s;
    return buf;
}

void save_csv(void) {
    FILE *f = fopen(CSV_FILE, "w");
    if (!f) { fprintf(stderr, "Cannot open %s for writing: %s\n", CSV_FILE, strerror(errno)); return; }

    /* Header */
    fprintf(f, "id,name,ean,buy_price,sell_price,quantity,currency,dph_level\n");

    for (int i = 0; i < count; i++) {
        csv_write_field(f, products[i].id);        fputc(',', f);
        csv_write_field(f, products[i].name);       fputc(',', f);
        fprintf(f, "%ld,", products[i].ean);
        fprintf(f, "%d,",  products[i].buy_price);
        fprintf(f, "%d,",  products[i].sell_price);
        fprintf(f, "%d,",  products[i].quantity);
        csv_write_field(f, products[i].currency);  fputc(',', f);
        fprintf(f, "%d\n", products[i].dph_level);
    }
    fclose(f);
}

void load_csv(void) {
    FILE *f = fopen(CSV_FILE, "r");
    if (!f) return; /* no file yet – start fresh */

    char line[512];
    int  first = 1;

    while (fgets(line, sizeof(line), f)) {
        if (first) { first = 0; continue; } /* skip header */
        /* strip newline */
        line[strcspn(line, "\r\n")] = '\0';
        if (line[0] == '\0') continue;

        char *p = line;
        char *fid   = strdup(csv_read_field(&p));
        char *fname = strdup(csv_read_field(&p));
        long  fean  = atol(csv_read_field(&p));
        int   fbuy  = atoi(csv_read_field(&p));
        int   fsell = atoi(csv_read_field(&p));
        int   fqty  = atoi(csv_read_field(&p));
        char *fcur  = strdup(csv_read_field(&p));
        int   fdph  = atoi(csv_read_field(&p));

        if (!ensure_capacity()) { free(fid); free(fname); free(fcur); break; }

        struct product *pr = &products[count];
        strncpy(pr->id,       fid,   sizeof(pr->id)   - 1);
        strncpy(pr->name,     fname, sizeof(pr->name)  - 1);
        pr->ean        = fean;
        pr->buy_price  = fbuy;
        pr->sell_price = fsell;
        pr->quantity   = fqty;
        strncpy(pr->currency, fcur, sizeof(pr->currency) - 1);
        pr->dph_level  = fdph;
        count++;

        free(fid); free(fname); free(fcur);
    }
    fclose(f);
    totalQuantity = count_total_quantity();
    printf("Loaded %d product(s) from %s\n", count, CSV_FILE);
}

/* =========================================================
 * DISPLAY HELPERS
 * ========================================================= */
static void print_header(int show_vat) {
    if (show_vat) {
        printf("%-20s %-30s %-14s %-14s %-14s %-14s %-10s %-6s %-10s\n",
               "ID", "Name", "EAN", "Buy (no VAT)", "Sell (no VAT)",
               "Sell (w/ VAT)", "Quantity", "VAT%", "Currency");
    } else {
        printf("%-20s %-30s %-14s %-14s %-14s %-10s %-6s %-10s\n",
               "ID", "Name", "EAN", "Buy Price", "Sell Price",
               "Quantity", "VAT%", "Currency");
    }
    printf("--------------------------------------------------------------------------------------------\n");
}

static void print_row(const struct product *p, int show_vat) {
    if (show_vat) {
        double sell_vat = p->sell_price * (1.0 + p->dph_level / 100.0);
        printf("%-20s %-30s %-14ld %-14d %-14d %-14.2f %-10d %-6d %-10s\n",
               p->id, p->name, p->ean,
               p->buy_price, p->sell_price, sell_vat,
               p->quantity, p->dph_level, p->currency);
    } else {
        printf("%-20s %-30s %-14ld %-14d %-14d %-10d %-6d %-10s\n",
               p->id, p->name, p->ean,
               p->buy_price, p->sell_price,
               p->quantity, p->dph_level, p->currency);
    }
}

/* =========================================================
 * OPERATIONS
 * ========================================================= */

void print_products(int show_vat) {
    printf("\nTotal products: %d\n", count);
    print_header(show_vat);
    for (int i = 0; i < count; i++)
        print_row(&products[i], show_vat);
    printf("Total stock quantity: %d / %d\n", totalQuantity, maxQuantity);
}

void show_product_by_id(const char *pid, int show_vat) {
    int idx = find_by_id(pid);
    if (idx == -1) { printf("Product with ID '%s' not found.\n", pid); return; }
    printf("\nProduct details:\n");
    print_header(show_vat);
    print_row(&products[idx], show_vat);
}

void search_by_name(const char *term, int show_vat) {
    char *uterm = to_uppercase(term);
    int found = 0;
    printf("\nSearch results for name '%s':\n", term);
    print_header(show_vat);
    for (int i = 0; i < count; i++) {
        char *uname = to_uppercase(products[i].name);
        if (strstr(uname, uterm)) {
            print_row(&products[i], show_vat);
            found++;
        }
        free(uname);
    }
    free(uterm);
    if (found == 0) printf("No products found.\n");
    else            printf("\nFound %d product(s).\n", found);
}

void search_by_price(int price, int use_sell, int show_vat) {
    /* use_sell: 1 = search sell price, 0 = search buy price */
    int found = 0, min_diff = -1;
    int closest[512]; int cn = 0;

    printf("\nSearch results for %s price = %d:\n",
           use_sell ? "sell" : "buy", price);
    print_header(show_vat);

    for (int i = 0; i < count; i++) {
        int p = use_sell ? products[i].sell_price : products[i].buy_price;
        if (p == price) { print_row(&products[i], show_vat); found++; }
        int diff = abs(p - price);
        if (min_diff == -1 || diff < min_diff) min_diff = diff;
    }

    if (found == 0) {
        printf("No exact match.\n");
        if (min_diff >= 0) {
            printf("\nClosest match(es):\n");
            print_header(show_vat);
            for (int i = 0; i < count; i++) {
                int p = use_sell ? products[i].sell_price : products[i].buy_price;
                if (abs(p - price) == min_diff)
                    closest[cn++] = i;
            }
            for (int i = 0; i < cn; i++)
                print_row(&products[closest[i]], show_vat);
            printf("\n%d closest match(es), diff = %d.\n", cn, min_diff);
        }
    } else {
        printf("\nFound %d product(s) with exact price.\n", found);
    }
}

void add_product(const char *id, const char *name, long ean,
                 int buy_price, int sell_price, int quantity,
                 const char *currency, int dph_level) {
    if (find_by_id(id) != -1) {
        printf("Product with ID '%s' already exists.\n", id);
        return;
    }
    if (!ensure_capacity()) return;

    struct product *p = &products[count];
    strncpy(p->id,       id,       sizeof(p->id)       - 1);
    strncpy(p->name,     name,     sizeof(p->name)     - 1);
    p->ean        = ean;
    p->buy_price  = buy_price;
    p->sell_price = sell_price;
    strncpy(p->currency, currency, sizeof(p->currency) - 1);
    p->dph_level  = dph_level;

    if (totalQuantity + quantity <= maxQuantity) {
        p->quantity = quantity;
        totalQuantity += quantity;
    } else {
        p->quantity = 0;
        printf("Warning: quantity defaulted to 0 (warehouse limit %d would be exceeded).\n", maxQuantity);
    }
    count++;
    save_csv();
    printf("Product '%s' added.\n", id);
}

void remove_product(const char *pid) {
    int idx = find_by_id(pid);
    if (idx == -1) { printf("Product '%s' not found.\n", pid); return; }

    /* Shift left */
    for (int i = idx; i < count - 1; i++)
        products[i] = products[i + 1];
    count--;
    totalQuantity = count_total_quantity();
    save_csv();
    printf("Product '%s' removed.\n", pid);
}

void change_product(const char *pid) {
    int idx = find_by_id(pid);
    if (idx == -1) { printf("Product '%s' not found.\n", pid); return; }

    struct product *p = &products[idx];
    char name[100], currency[10];
    long ean;
    int  buy_price, sell_price, quantity, dph_level;

    printf("Name       [%s]: ", p->name);
    scanf(" %[^\n]", name);
    printf("EAN        [%ld]: ", p->ean);
    scanf(" %ld", &ean);
    printf("Buy price  [%d]: ", p->buy_price);
    scanf(" %d", &buy_price);
    printf("Sell price [%d]: ", p->sell_price);
    scanf(" %d", &sell_price);
    printf("Quantity   [%d]: ", p->quantity);
    scanf(" %d", &quantity);
    printf("Currency   [%s]: ", p->currency);
    scanf(" %9s", currency);
    printf("VAT level  [%d]: ", p->dph_level);
    scanf(" %d", &dph_level);

    int old_qty = p->quantity;

    strncpy(p->name,     name,     sizeof(p->name)     - 1);
    p->ean        = ean;
    p->buy_price  = buy_price;
    p->sell_price = sell_price;
    p->quantity   = quantity;
    strncpy(p->currency, currency, sizeof(p->currency) - 1);
    p->dph_level  = dph_level;

    if (count_total_quantity() > maxQuantity) {
        p->quantity = old_qty;
        printf("Quantity not changed – would exceed warehouse limit %d.\n", maxQuantity);
    } else {
        totalQuantity = count_total_quantity();
    }
    save_csv();
    printf("Product '%s' updated.\n", pid);
}

/* =========================================================
 * MENU
 * ========================================================= */
static void flush_stdin(void) {
    int c;
    while ((c = getchar()) != '\n' && c != EOF);
}

static char menu(void) {
    printf("=== Warehouse Management ===\n");
    printf("P - Print all products\n");
    printf("V - Print all products with VAT prices\n");
    printf("A - Add product\n");
    printf("N - Search by name\n");
    printf("S - Search by sell price\n");
    printf("B - Search by buy price\n");
    printf("D - Show product details by ID\n");
    printf("R - Remove product\n");
    printf("C - Change product\n");
    printf("Q - Warehouse capacity\n");
    printf("X - Exit\n");
    printf("Choice: ");
    char choice;
    scanf(" %c", &choice);
    return toupper((unsigned char)choice);
}

/* =========================================================
 * MAIN
 * ========================================================= */
int main(void) {
    /* Seed the dynamic array */
    capacity = DEFAULT_CAPACITY;
    products = malloc(capacity * sizeof(struct product));
    if (!products) { fprintf(stderr, "Out of memory\n"); return 1; }
    memset(products, 0, capacity * sizeof(struct product));

    /* Load persisted data */
    load_csv();

    /* If the file was empty, pre-populate with demo data */
    if (count == 0) {
        add_product("US001", "Laptop",     5901234123457L, 900, 1200, 10, "USD", 21);
        add_product("US002", "Mouse",      4006381333931L,  15,   25, 50, "USD", 21);
        add_product("US003", "Keyboard",   3700234123452L,  50,   75, 30, "USD", 21);
        add_product("US004", "Monitor",    5901844723451L, 220,  300, 15, "USD", 21);
        add_product("US005", "Headphones", 4902505522056L,  55,   80, 25, "USD", 21);
    }

    for (;;) {
        printf("\n");
        char choice = menu();
        printf("\n");

        switch (choice) {
            case 'P':
                print_products(0);
                break;

            case 'V':
                print_products(1);
                break;

            case 'A': {
                char id[20], name[100], currency[10];
                long ean;
                int  buy_price, sell_price, quantity, dph_level;
                printf("Product ID: ");     scanf(" %19s",  id);
                printf("Name: ");           scanf(" %[^\n]", name);
                printf("EAN: ");            scanf(" %ld",   &ean);
                printf("Buy price: ");      scanf(" %d",    &buy_price);
                printf("Sell price: ");     scanf(" %d",    &sell_price);
                printf("Quantity: ");       scanf(" %d",    &quantity);
                printf("Currency (CZK/USD/EUR): "); scanf(" %9s", currency);
                printf("VAT level (%%, e.g. 0/10/21): "); scanf(" %d", &dph_level);
                add_product(id, name, ean, buy_price, sell_price, quantity, currency, dph_level);
                break;
            }

            case 'N': {
                char term[100];
                int  show_vat;
                printf("Search term: ");       scanf(" %[^\n]", term);
                printf("Show VAT price? (1=yes, 0=no): "); scanf(" %d", &show_vat);
                search_by_name(term, show_vat);
                break;
            }

            case 'S': {
                int price, show_vat;
                printf("Sell price to search: "); scanf(" %d", &price);
                printf("Show VAT price? (1=yes, 0=no): "); scanf(" %d", &show_vat);
                search_by_price(price, 1, show_vat);
                break;
            }

            case 'B': {
                int price, show_vat;
                printf("Buy price to search: "); scanf(" %d", &price);
                printf("Show VAT price? (1=yes, 0=no): "); scanf(" %d", &show_vat);
                search_by_price(price, 0, show_vat);
                break;
            }

            case 'D': {
                char pid[20];
                int  show_vat;
                printf("Product ID: "); scanf(" %19s", pid);
                printf("Show VAT price? (1=yes, 0=no): "); scanf(" %d", &show_vat);
                show_product_by_id(pid, show_vat);
                break;
            }

            case 'R': {
                char pid[20];
                printf("Product ID to remove: "); scanf(" %19s", pid);
                remove_product(pid);
                break;
            }

            case 'C': {
                char pid[20];
                printf("Product ID to change: "); scanf(" %19s", pid);
                change_product(pid);
                break;
            }

            case 'Q':
                printf("Warehouse: %d used / %d capacity\n", totalQuantity, maxQuantity);
                printf("Free slots: %d\n", maxQuantity - totalQuantity);
                break;

            case 'X':
                printf("Goodbye.\n");
                free(products);
                return 0;

            default:
                printf("Unrecognized choice.\n");
        }

        printf("\nPress Enter to continue...");
        flush_stdin();
        getchar();
    }
}