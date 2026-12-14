#include <stdio.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>
#include <errno.h>
#include <android/log.h>
#include <ctype.h>
#include <sys/xattr.h>
#include <sys/wait.h>
#include <signal.h>
#include <pthread.h>
#include <sys/system_properties.h>
#include <time.h>
#include "clean_rect.h"
#include "panel_activity.h"
#include "scroll_clean.h"
#include "touch_monitor.h"

static const char* kTAG = "a9EinkService";
#define LOGI(...) ((void)__android_log_print(ANDROID_LOG_INFO, kTAG, __VA_ARGS__))
#define LOGE(...) ((void)__android_log_print(ANDROID_LOG_ERROR, kTAG, __VA_ARGS__))

#define SOCKET_NAME "0a9_eink_socket"
#define BUFFER_SIZE 512
#define SPEED_DISPLAY_MODE "521"

static const char* theme_styles[] = {
        "TONAL_SPOT",
        "VIBRANT",
        "RAINBOW",
        "EXPRESSIVE",
        "FRUIT_SALAD",
        "SPRITZ"
};

int valid_number(const char *s) {
    if(strlen(s) > 4 || strlen(s) == 0)
        return 0;

    while (*s)
        if (isdigit(*s++) == 0) return 0;

    return 1;
}

static int valid_display_mode(const char *s) {
    size_t len = strlen(s);
    if (len == 0 || len > 7)
        return 0;
    while (*s)
        if (isdigit(*s++) == 0) return 0;
    return 1;
}

int valid_hex_color(const char *s) {
    if (strlen(s) != 6)
        return 0;

    while (*s)
        if (!isxdigit(*s++)) return 0;

    return 1;
}

void sanitize_input(int theme_style_index, const char* hex_color, char* sanitized_theme_style, char* sanitized_hex_color) {
    if (theme_style_index < 0 || theme_style_index > 5) {
        theme_style_index = 5; // Default to monotone
    }
    strcpy(sanitized_theme_style, theme_styles[theme_style_index]);

    if (!valid_hex_color(hex_color)) {
        strcpy(sanitized_hex_color, "333333");
    } else {
        strcpy(sanitized_hex_color, hex_color);
    }
}

void generate_json_string(char* json_str, const char* theme_style, const char* hex_color) {
    sprintf(json_str, "{\"android.theme.customization.theme_style\":\"%s\",\"android.theme.customization.color_source\":\"preset\",\"android.theme.customization.system_palette\":\"%s\"}", theme_style, hex_color);
}

void execute_settings_command(const char* json_str) {
    pid_t pid = fork();
    if (pid == 0) {
        execl("/system/bin/settings", "settings", "put", "secure", "theme_customization_overlay_packages", json_str, (char *)NULL);
        LOGE("execlp failed: %s", strerror(errno));
        exit(EXIT_FAILURE);
    } else if (pid < 0) {
        LOGE("fork failed: %s", strerror(errno));
    } else {
        wait(NULL);
    }
}

void applyThemeCustomization(int theme_style_index, const char* hex_color) {
    char sanitized_theme_style[20];
    char sanitized_hex_color[7];
    char json_str[BUFFER_SIZE];

    sanitize_input(theme_style_index, hex_color, sanitized_theme_style, sanitized_hex_color);
    generate_json_string(json_str, sanitized_theme_style, sanitized_hex_color);
    execute_settings_command(json_str);
}

void epdForceClear() {
    const char* filePath = "/sys/devices/platform/soc/soc:qcom,dsi-display-primary/epd_force_clear";
    int fd = open(filePath, O_WRONLY);
    if (fd == -1) {
        LOGE("Error writing to %s: %s\n", filePath, strerror(errno));
        return;
    }
    if (write(fd, "1", 1) == -1) {
        LOGE("Error writing to %s: %s\n", filePath, strerror(errno));
    }
    close(fd);
}

/* The maXTouch driver of the A9 resets the controller on a write here and initialises it again, which also
   recalibrates it: the way out when water on the panel left it reporting no touches. Takes about 0.8 s. */
void resetTouchController() {
    const char* filePath = "/sys/bus/i2c/devices/2-004b/chip_reset";
    int fd = open(filePath, O_WRONLY);
    if (fd == -1) {
        LOGE("Error writing to %s: %s\n", filePath, strerror(errno));
        return;
    }
    if (write(fd, "1", 1) == -1) {
        LOGE("Error writing to %s: %s\n", filePath, strerror(errno));
    } else {
        LOGI("Touch controller reset");
    }
    close(fd);
}

void epdCommitBitmap() {
    const char* filePath = "/sys/devices/platform/soc/soc:qcom,dsi-display-primary/epd_commit_bitmap";
    int fd = open(filePath, O_WRONLY);
    if (fd == -1) {
        LOGE("Error writing to %s: %s\n", filePath, strerror(errno));
        return;
    }
    if (write(fd, "1", 1) == -1) {
        LOGE("Error writing to %s: %s\n", filePath, strerror(errno));
    }
    close(fd);
}

void writeToEpdDisplayMode(const char* value) {
    const char* filePath = "/sys/devices/platform/soc/soc:qcom,dsi-display-primary/epd_display_mode";
    if(!valid_display_mode(value)){
        LOGE("Error writing to %s: Invalid Number\n", filePath);
        return;
    }

    int fd = open(filePath, O_WRONLY);
    if (fd == -1) {
        LOGE("Error writing to %s: %s\n", filePath, strerror(errno));
        return;
    }
    if (write(fd, value, strlen(value)) == -1) {
        LOGE("Error writing to %s: %s\n", filePath, strerror(errno));
    }
    close(fd);
}

void setWhiteThreshold(const char* brightness) {
    const char* whiteThresholdPath ="/sys/devices/platform/soc/soc:qcom,dsi-display-primary/epd_white_threshold";
    if(!valid_number(brightness)){
        LOGE("Error writing to %s: Invalid Number\n", whiteThresholdPath);
        return;
    }
    int fd = open(whiteThresholdPath, O_WRONLY);
    if (fd == -1) {
        LOGE("Error writing to %s: %s\n", whiteThresholdPath, strerror(errno));
        return;
    }
    if (write(fd, brightness, strlen(brightness)) == -1) {
        LOGE("Error writing to %s: %s\n", whiteThresholdPath, strerror(errno));
    }
    close(fd);
}

void setBlackThreshold(const char* brightness) {
    const char* blackThresholdPath = "/sys/devices/platform/soc/soc:qcom,dsi-display-primary/epd_black_threshold";
    if(!valid_number(brightness)){
        LOGE("Error writing to %s: Invalid Number\n", blackThresholdPath);
        return;
    }
    int fd = open(blackThresholdPath, O_WRONLY);
    if (fd == -1) {
        LOGE("Error writing to %s: %s\n", blackThresholdPath, strerror(errno));
        return;
    }
    if (write(fd, brightness, strlen(brightness)) == -1) {
        LOGE("Error writing to %s: %s\n", blackThresholdPath, strerror(errno));
    }
    close(fd);
}

void setContrast(const char* brightness) {
    const char* contrastPath = "/sys/devices/platform/soc/soc:qcom,dsi-display-primary/epd_contrast";
    if(!valid_number(brightness)){
        LOGE("Error writing to %s: Invalid Number\n", contrastPath);
        return;
    }
    int fd = open(contrastPath, O_WRONLY);
    if (fd == -1) {
        LOGE("Error writing to %s: %s\n", contrastPath, strerror(errno));
        return;
    }
    if (write(fd, brightness, strlen(brightness)) == -1) {
        LOGE("Error writing to %s: %s\n", contrastPath, strerror(errno));
    }
    close(fd);
}

void writeLockscreenProp(const char* value) {
    if(!valid_number(value)){
        LOGE("Error setting static lockscreen: Invalid Number\n");
        return;
    }
    pid_t pid = fork();
    if (pid == 0) {
        execl("/system/bin/setprop", "setprop", "sys.linevibrator_type", value, (char *)NULL);
        LOGE("execlp failed: %s", strerror(errno));
        exit(EXIT_FAILURE);
    } else if (pid < 0) {
        LOGE("fork failed: %s", strerror(errno));
    } else {
        wait(NULL);
    }
}

void writeMaxBrightnessProp(const char* value) {
    if(!valid_number(value)){
        LOGE("Error setting static lockscreen: Invalid Number\n");
        return;
    }
    pid_t pid = fork();
    if (pid == 0) {
        execl("/system/bin/setprop", "setprop", "sys.linevibrator_touch", value, (char *)NULL);
        LOGE("execlp failed: %s", strerror(errno));
        exit(EXIT_FAILURE);
    } else if (pid < 0) {
        LOGE("fork failed: %s", strerror(errno));
    } else {
        wait(NULL);
    }
}

void writeWakeOnVolumeProp(const char* value) {
    if(!valid_number(value)){
        LOGE("Error setting static lockscreen: Invalid Number\n");
        return;
    }
    pid_t pid = fork();
    if (pid == 0) {
        execl("/system/bin/setprop", "setprop", "sys.wakeup_on_volume", value, (char *)NULL);
        LOGE("execlp failed: %s", strerror(errno));
        exit(EXIT_FAILURE);
    } else if (pid < 0) {
        LOGE("fork failed: %s", strerror(errno));
    } else {
        wait(NULL);
    }
}

static pthread_mutex_t display_mode_lock = PTHREAD_MUTEX_INITIALIZER;
static char app_display_mode[8];
static int scroll_speed_enabled = 0;
static int scroll_speed_active = 0;
static int scroll_clean_variant = 0;
static int scroll_clean_variant_in_speed = 0;

void setAppDisplayMode(const char* value) {
    pthread_mutex_lock(&display_mode_lock);
    snprintf(app_display_mode, sizeof(app_display_mode), "%s", value);
    if (!scroll_speed_active)
        writeToEpdDisplayMode(value);
    pthread_mutex_unlock(&display_mode_lock);
}

/*
 * The vendor composer redraws the changed pixels with a 37-70 frame bridge waveform (a visible
 * flash) whenever the mode number changes. Our patched composer skips that bridge for values
 * carrying this bit; the stock one never reads it. 0x100 and 0x400 are taken: the composer sets
 * 0x100 itself and 0x400 selects 1-bit ordered dithering in Balanced and Smooth.
 */
#define DISPLAY_MODE_NO_TRANSITION 0x800

static void writeDisplayModeWithoutTransition(const char* value, int extra_bits) {
    char flagged[8];
    snprintf(flagged, sizeof(flagged), "%d", atoi(value) | DISPLAY_MODE_NO_TRANSITION | extra_bits);
    writeToEpdDisplayMode(flagged);
}

/*
 * The way back follows the variant Speed was entered with: the hook read that variant's bits, and a
 * variant changed during the scroll does not match what it recorded.
 */
static after_scroll restoreAppDisplayModeLocked(void) {
    if (!scroll_speed_active)
        return AFTER_SCROLL_NOTHING;
    scroll_speed_active = 0;
    if (strcmp(app_display_mode, SPEED_DISPLAY_MODE) == 0)
        return AFTER_SCROLL_NOTHING;
    after_scroll next = after_scroll_for(scroll_clean_variant_in_speed);
    if (next == AFTER_SCROLL_BRIDGE_AND_REPAINT)
        /* With the bridge the composer redraws only the pixels Speed left behind: the scroll area. */
        writeToEpdDisplayMode(app_display_mode);
    else
        /*
         * No bridge: the repaint redraws the blocks Speed touched in the app's mode and the hook
         * cleans them once frames stop coming, or the hook cleans the pixels Speed drew at once.
         */
        writeDisplayModeWithoutTransition(app_display_mode, 0);
    return next;
}

/*
 * The composer applies the bridge to the next frame only. After a scroll has settled no frame
 * comes, so SurfaceFlinger repaints the unchanged screen (transaction 1004) to deliver one.
 */
static void requestRepaint(void) {
    pid_t pid = fork();
    if (pid == 0) {
        execl("/system/bin/service", "service", "call", "SurfaceFlinger", "1004", (char *)NULL);
        LOGE("execl failed: %s", strerror(errno));
        exit(EXIT_FAILURE);
    } else if (pid < 0) {
        LOGE("fork failed: %s", strerror(errno));
    } else {
        waitpid(pid, NULL, 0);
    }
}

static unsigned nextCleanRequest(void) {
    static unsigned request;
    if (!request)
        request = (unsigned)time(NULL);
    return ++request;
}

static void setCleanRequest(const char *value) {
    if (__system_property_set(CLEAN_RECT_PROPERTY, value) != 0)
        LOGE("Failed to set %s", CLEAN_RECT_PROPERTY);
}

/*
 * The composer hook has recorded the pixels Speed drew; it runs the vendor's full clear for the
 * app's mode with every other pixel masked, or softly drives just those pixels with GL16 inside that
 * clear's frames, so no repaint and no bridge are needed.
 */
static void cleanScrolledArea(int softly) {
    char value[PROP_VALUE_MAX];
    if (clean_speed_area_property_value(nextCleanRequest(), softly, value, sizeof value))
        setCleanRequest(value);
}

static void restoreAppDisplayMode(void) {
    pthread_mutex_lock(&display_mode_lock);
    after_scroll next = restoreAppDisplayModeLocked();
    pthread_mutex_unlock(&display_mode_lock);
    if (next == AFTER_SCROLL_CLEAN || next == AFTER_SCROLL_CLEAN_SOFTLY)
        cleanScrolledArea(next == AFTER_SCROLL_CLEAN_SOFTLY);
    else if (next != AFTER_SCROLL_NOTHING)
        requestRepaint();
}

static void onScrollStarted(void) {
    pthread_mutex_lock(&display_mode_lock);
    /* Until A9 Service has sent the app's mode there is nothing to return to after the scroll. */
    if (scroll_speed_enabled && !scroll_speed_active && app_display_mode[0]) {
        scroll_speed_active = 1;
        scroll_clean_variant_in_speed = scroll_clean_variant;
        if (strcmp(app_display_mode, SPEED_DISPLAY_MODE) != 0)
            writeDisplayModeWithoutTransition(SPEED_DISPLAY_MODE,
                                              scroll_clean_display_bits(scroll_clean_variant_in_speed));
    }
    pthread_mutex_unlock(&display_mode_lock);
}

static void onScrollEnded(void) {
    restoreAppDisplayMode();
}

void setScrollSpeedEnabled(int enabled) {
    pthread_mutex_lock(&display_mode_lock);
    scroll_speed_enabled = enabled;
    pthread_mutex_unlock(&display_mode_lock);
    if (!enabled)
        restoreAppDisplayMode();
}

static void setScrollCleanVariant(int variant) {
    pthread_mutex_lock(&display_mode_lock);
    scroll_clean_variant = variant;
    pthread_mutex_unlock(&display_mode_lock);
}

/*
 * epd_force_clear reaches the same ClearGhosting latch as a masked clean, so a full refresh that
 * lands while a clean waits would run masked. The hook drops the waiting clean first; the wait
 * below gives its watcher time to wake on the property.
 */
static void forceClear(void) {
    char value[PROP_VALUE_MAX];
    if (clean_cancel_property_value(nextCleanRequest(), value, sizeof value)) {
        setCleanRequest(value);
        usleep(20000);
    }
    epdForceClear();
}

static void cleanRect(const char *args) {
    char value[PROP_VALUE_MAX];
    if (clean_rect_property_value(args, nextCleanRequest(), value, sizeof value))
        setCleanRequest(value);
    else
        LOGE("Invalid clean rect: %s", args);
}

void processCommand(const char* command) {
    if (strcmp(command, "cm") == 0) {
        epdCommitBitmap();
    } else if (strcmp(command, "r") == 0) {
        forceClear();
    } else if (strcmp(command, "tchr") == 0) {
        resetTouchController();
    } else if (strcmp(command, "c") == 0) {
        setAppDisplayMode("515");
    } else if (strcmp(command, "b") == 0) {
        setAppDisplayMode("513");
    } else if (strcmp(command, "s") == 0) {
        setAppDisplayMode("518");
    } else if (strcmp(command, "p") == 0) {
        setAppDisplayMode(SPEED_DISPLAY_MODE);
    } else if (strcmp(command, "tsc1") == 0) {
        setScrollSpeedEnabled(1);
    } else if (strcmp(command, "tsc0") == 0) {
        setScrollSpeedEnabled(0);
    } else if (strncmp(command, "trc", 3) == 0 && command[3] >= '0' &&
               command[3] < '0' + SCROLL_CLEAN_VARIANTS && command[4] == '\0') {
        setScrollCleanVariant(command[3] - '0');
    } else if (strncmp(command, "rcl ", 4) == 0) {
        cleanRect(command + 4);
    } else if (strncmp(command, "tsd", 3) == 0) {
        if (valid_number(command + 3))
            touch_monitor_set_settle_ms(atoi(command + 3));
    } else if (strncmp(command, "tsm", 3) == 0) {
        if (valid_number(command + 3))
            touch_monitor_set_max_speed_after_lift_ms(atoi(command + 3));
    } else if (strncmp(command, "stw", 3) == 0) {
        if(valid_number(command+3))
            setWhiteThreshold(command+3);
    } else if (strncmp(command, "stl", 3) == 0) {
        if(valid_number(command+3))
            writeLockscreenProp(command+3);
    } else if (strncmp(command, "stb", 3) == 0) {
        if(valid_number(command+3))
            setBlackThreshold(command+3);
    } else if (strncmp(command, "sco", 3) == 0) {
        if(valid_number(command+3))
            setContrast(command+3);
    } else if (strncmp(command, "smb", 3) == 0) {
        if(valid_number(command+3))
            writeMaxBrightnessProp(command+3);
    } else if (strncmp(command, "wov", 3) == 0) {
        if(valid_number(command+3))
            writeWakeOnVolumeProp(command+3);
    } else if (strncmp(command, "theme", 5) == 0) {
        int theme_style_index;
        char hex_color[7];
        if (sscanf(command + 5, "%d %6s", &theme_style_index, hex_color) == 2) {
            applyThemeCustomization(theme_style_index, hex_color);
        } else {
            LOGE("Invalid theme command format");
        }
    } else {
        LOGE("Unknown command: %s", command);
    }
}

_Noreturn void setupServer() {
    int server_sockfd, client_sockfd;
    struct sockaddr_un server_addr;
    char buffer[BUFFER_SIZE];
    socklen_t socket_length = sizeof(server_addr.sun_family) + strlen(SOCKET_NAME);

    server_sockfd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (server_sockfd < 0) {
        LOGE("Socket creation failed: %s", strerror(errno));
        exit(EXIT_FAILURE);
    }

    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sun_family = AF_UNIX;
    strncpy(server_addr.sun_path, SOCKET_NAME, sizeof(server_addr.sun_path) - 1);
    server_addr.sun_path[0] = 0;

    if (bind(server_sockfd, (struct sockaddr*)&server_addr, socket_length) < 0) {
        LOGE("Socket bind failed: %s", strerror(errno));
        close(server_sockfd);
        exit(EXIT_FAILURE);
    }

    if (listen(server_sockfd, 50) < 0) {
        LOGE("Socket listen failed: %s", strerror(errno));
        close(server_sockfd);
        exit(EXIT_FAILURE);
    }

    LOGI("Server started listening.");

    while (1) {
        client_sockfd = accept(server_sockfd, NULL, NULL);
        if (client_sockfd < 0) {
            LOGE("Socket accept failed: %s", strerror(errno));
            continue;
        }

        while (1) {
            memset(buffer, 0, BUFFER_SIZE);
            ssize_t num_read = read(client_sockfd, buffer, BUFFER_SIZE - 1);
            if (num_read > 0) {
                buffer[num_read] = '\0';
                char* cmd = strtok(buffer, "\n");
                while (cmd != NULL) {
                    processCommand(cmd);
                    cmd = strtok(NULL, "\n");
                }
            } else if (num_read == 0) {
                LOGI("Client disconnected");
                break;
            } else {
                LOGE("Socket read failed: %s", strerror(errno));
                break;
            }
        }

        close(client_sockfd);
    }

    close(server_sockfd);
}

int main(void) {
    signal(SIGHUP, SIG_IGN);
    touch_monitor_callbacks callbacks = { onScrollStarted, onScrollEnded, panel_activity_last_update_ms };
    panel_activity_start();
    touch_monitor_start(callbacks);
    setupServer();
    return 0;
}