/* Shell Commands Interface for Merged IMU Device
 * Contains all user-facing shell commands for device control and monitoring
 */

#ifndef SHELL_COMMANDS_H
#define SHELL_COMMANDS_H

#include <zephyr/shell/shell.h>

/* Shell command handlers - These need to be accessible to main.c for registration */
#if IS_ENABLED(CONFIG_SHELL)

int sh_set_server(const struct shell *sh, size_t argc, char **argv);
int sh_status(const struct shell *sh, size_t argc, char **argv);
int sh_list_clients(const struct shell *sh, size_t argc, char **argv);
int sh_clear_clients(const struct shell *sh, size_t argc, char **argv);
int sh_imu_status(const struct shell *sh, size_t argc, char **argv);
int sh_motor_control(const struct shell *sh, size_t argc, char **argv);
int sh_peer_status(const struct shell *sh, size_t argc, char **argv);
int sh_lua_exec(const struct shell *shell, size_t argc, char *argv[]);
int sh_lua_file(const struct shell *shell, size_t argc, char *argv[]);
int sh_filesystem_control(const struct shell *sh, size_t argc, char **argv);
int sh_udp_test(const struct shell *shell, size_t argc, char *argv[]);

#endif /* CONFIG_SHELL */

#endif /* SHELL_COMMANDS_H */
