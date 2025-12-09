/*
 * sysreport.c - Professional System Status Reporting Tool (v3.2)
 *
 * Copyright (C) 2025 by SJY
 * Licensed under GPLv2 or later, see file LICENSE in this source tree.
 */

//applet:IF_SYSREPORT(APPLET(sysreport, BB_DIR_BIN, BB_SUID_DROP))
//===================================================================

#include "libbb.h"
#include <sys/sysinfo.h>
#include <sys/utsname.h>
#include <sys/vfs.h>

//usage:#define sysreport_trivial_usage
//usage:       ""
//usage:#define sysreport_full_usage "\n\n"
//usage:       "Display comprehensive system metrics.\n"

static void print_header(const char *title)
{
    int len = strlen(title);
    int padding = (60 - len) / 2;
    printf("\n");
    printf("┌────────────────────────────────────────────────────────────┐\n");
    printf("│%*s%s%*s│\n", padding, "", title, 60 - padding - len, "");
    printf("└────────────────────────────────────────────────────────────┘\n");
}

static void print_kernel_info(void)
{
    struct utsname os_info;
    if (uname(&os_info) == 0) {
        printf(" [OS Info]\n");
        printf("  Kernel Release : %s\n", os_info.release);
        printf("  Kernel Version : %s\n", os_info.version);
        printf("  Architecture   : %s\n", os_info.machine);
    } else {
        perror("uname failed");
    }
}

static void print_memory_info(struct sysinfo *info)
{
    long mb = 1024 * 1024;
    long total_ram = info->totalram / mb;
    long free_ram = info->freeram / mb;
    long used_ram = total_ram - free_ram;
    int usage_pct = (int)((used_ram * 100) / total_ram);

    printf(" [Memory Usage]\n");
    printf("  RAM Total      : %ld MB\n", total_ram);
    printf("  RAM Used       : %ld MB (%d%%)\n", used_ram, usage_pct);
    printf("  RAM Free       : %ld MB\n", free_ram);
}

static void print_disk_info(void)
{
    struct statfs fs;
    if (statfs("/", &fs) == 0) {
        unsigned long long total_bytes = fs.f_blocks * fs.f_bsize;
        unsigned long long free_bytes = fs.f_bfree * fs.f_bsize;
        unsigned long long used_bytes = total_bytes - free_bytes;
        
        double total_gb = (double)total_bytes / (1024*1024*1024);
        double used_gb = (double)used_bytes / (1024*1024*1024);
        int usage_pct = (int)((used_bytes * 100) / total_bytes);

        printf(" [Root Filesystem (/)]\n");
        printf("  Total Size     : %.2f GB\n", total_gb);
        printf("  Used Space     : %.2f GB (%d%%)\n", used_gb, usage_pct);
    } else {
        perror("statfs failed");
    }
}

struct cpu_stats {
    unsigned long long user, nice, system, idle;
};

static int get_cpu_stats(struct cpu_stats *s)
{
    FILE *fp = fopen("/proc/stat", "r");
    char buffer[256];
    if (!fp) return -1;

    if (fgets(buffer, sizeof(buffer), fp)) {
        sscanf(buffer, "cpu %llu %llu %llu %llu", 
               &s->user, &s->nice, &s->system, &s->idle);
    }
    fclose(fp);
    return 0;
}

static void print_cpu_usage(void)
{
    struct cpu_stats s1, s2;
    unsigned long long total1, total2, total_diff, idle_diff;
    double cpu_usage = 0.0;
    
    printf(" [CPU Usage]\n");
    printf("  Sampling CPU usage (1 sec)... ");
    fflush(stdout);

    if (get_cpu_stats(&s1) < 0) {
        printf("Failed to read /proc/stat\n");
        return;
    }

    sleep(1);

    if (get_cpu_stats(&s2) < 0) {
        printf("Failed\n");
        return;
    }

    total1 = s1.user + s1.nice + s1.system + s1.idle;
    total2 = s2.user + s2.nice + s2.system + s2.idle;
    total_diff = total2 - total1;
    idle_diff = s2.idle - s1.idle;

    if (total_diff > 0) {
        cpu_usage = (double)(total_diff - idle_diff) / total_diff * 100.0;
    }

    printf("Done.\n");
    printf("  CPU Usage      : %.2f%%\n", cpu_usage);
}

static void print_network_info(void)
{
    FILE *fp = fopen("/proc/net/dev", "r");
    char buffer[1024];
    
    printf(" [Network Traffic]\n");
    if (!fp) {
        perror("  Cannot open /proc/net/dev");
        return;
    }

    fgets(buffer, sizeof(buffer), fp); // skip header 1
    fgets(buffer, sizeof(buffer), fp); // skip header 2

    printf("  %-10s  %-15s  %-15s\n", "Interface", "RX Bytes", "TX Bytes");
    printf("  %-10s  %-15s  %-15s\n", "----------", "---------------", "---------------");

    while (fgets(buffer, sizeof(buffer), fp)) {
        char iface[32];
        unsigned long long rx_bytes, tx_bytes, d; 
        char *ptr = buffer;
        char *colon;
        int ret;

        while (*ptr == ' ') ptr++;
        colon = strchr(ptr, ':');
        
        if (colon) {
            *colon = ' '; 
            sscanf(ptr, "%s", iface);
            ptr = colon + 1;
            ret = sscanf(ptr, "%llu %llu %llu %llu %llu %llu %llu %llu %llu",
                   &rx_bytes, &d,&d,&d,&d,&d,&d,&d, &tx_bytes);

            if (ret >= 9) {
                printf("  %-10s  %-15llu  %-15llu\n", iface, rx_bytes, tx_bytes);
            }
        }
    }
    fclose(fp);
}

static void print_uptime(long uptime_sec)
{
    int days = uptime_sec / (24 * 3600);
    int hours, minutes;
    
    uptime_sec %= (24 * 3600);
    hours = uptime_sec / 3600;
    uptime_sec %= 3600;
    minutes = uptime_sec / 60;
    
    printf(" [System Uptime]\n");
    printf("  Up Time        : %d days, %02d:%02d\n", days, hours, minutes);
}

int sysreport_main(int argc, char **argv) MAIN_EXTERNALLY_VISIBLE;
int sysreport_main(int argc, char **argv)
{
    struct sysinfo info;
    (void)argc; (void)argv; 

    if (sysinfo(&info) != 0) {
        perror("sysinfo error");
        return EXIT_FAILURE;
    }

    print_header("BUSYBOX SYSTEM REPORTER v3.2");
    print_kernel_info();     printf("\n");
    print_cpu_usage();       printf("\n");
    print_memory_info(&info);printf("\n");
    print_disk_info();       printf("\n");
    print_network_info();    printf("\n");
    print_uptime(info.uptime);
    print_header("END OF REPORT");
    printf("\n");

    return EXIT_SUCCESS;
}
