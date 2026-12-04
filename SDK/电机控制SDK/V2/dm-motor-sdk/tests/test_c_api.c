/*
 * C ABI 冒烟测试：不依赖任何硬件。
 *
 * 目的：
 *  1. 用 C 编译器（而不是 C++）证明 dmc.h 是合法 C 头文件；
 *  2. 证明库/头版本、结构体布局、错误码在 C 侧都可用；
 *  3. 证明配置校验与"打开失败"路径返回的是状态码而不是崩溃。
 */

#include <stdio.h>
#include <string.h>

#include "dmc_c/dmc.h"

static int g_failures = 0;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);           \
            ++g_failures;                                                    \
        }                                                                    \
    } while (0)

static void make_device(dmc_device_desc_t* dev, const char* interface_name) {
    memset(dev, 0, sizeof(*dev));
    dev->backend = DMC_BACKEND_SOCKETCAN;
    dev->interface = interface_name;
    dev->fd = 1;
    dev->brs = 1;
    dev->enable_termination = 0;
}

static void make_motor(dmc_motor_desc_t* motor, const char* name,
                       uint16_t can_id, int32_t mode) {
    memset(motor, 0, sizeof(*motor));
    motor->device_index = 0;
    motor->channel = 0;
    motor->name = name;
    motor->type = DMC_MOTOR_DM4310;
    motor->mode = mode;
    motor->can_id = can_id;
    motor->master_id = 0x10;
    motor->rx_timeout_ms = 20;
}

static void test_version(void) {
    dmc_status_t status;
    memset(&status, 0, sizeof(status));

    CHECK(dmc_version_string() != NULL);
    CHECK(dmc_check_version(DMC_VERSION_INT) == 1);
    /* 次版本比库高，应当判为不配套。 */
    CHECK(dmc_check_version(DMC_VERSION_INT + 0x00000100u) == 0);
    /* 主版本不同，必须判为不配套。 */
    CHECK(dmc_check_version(DMC_VERSION_INT + 0x00010000u) == 0);
    printf("version: %s\n", dmc_version_string());
}

static void test_abi(void) {
    dmc_status_t status;
    memset(&status, 0, sizeof(status));

    const int32_t rc = dmc_abi_check(
        sizeof(dmc_status_t), sizeof(dmc_device_desc_t),
        sizeof(dmc_motor_desc_t), sizeof(dmc_command_t),
        sizeof(dmc_motor_state_t), sizeof(dmc_bus_diagnostics_t),
        sizeof(dmc_transport_stats_t), &status);
    CHECK(rc == DMC_OK);
    CHECK(status.code == DMC_OK);

    /* 故意传错一个尺寸，必须被拒绝并给出可读原因。 */
    memset(&status, 0, sizeof(status));
    const int32_t bad =
        dmc_abi_check(sizeof(dmc_status_t) + 1, sizeof(dmc_device_desc_t),
                      sizeof(dmc_motor_desc_t), sizeof(dmc_command_t),
                      sizeof(dmc_motor_state_t), sizeof(dmc_bus_diagnostics_t),
                      sizeof(dmc_transport_stats_t), &status);
    CHECK(bad == DMC_ERR_INVALID_ARGUMENT);
    CHECK(strstr(status.message, "dmc_status_t") != NULL);
    printf("abi sizes: status=%zu device=%zu motor=%zu command=%zu state=%zu\n",
           sizeof(dmc_status_t), sizeof(dmc_device_desc_t),
           sizeof(dmc_motor_desc_t), sizeof(dmc_command_t),
           sizeof(dmc_motor_state_t));
}

static void test_create_validation(void) {
    dmc_status_t status;
    dmc_device_desc_t dev;
    dmc_motor_desc_t motor;

    memset(&status, 0, sizeof(status));
    make_device(&dev, "dmcnone0");
    make_motor(&motor, "joint1", 0x01, DMC_MODE_VEL);

    /* 空设备数组 */
    CHECK(dmc_system_create(NULL, 0, &motor, 1, &status) == NULL);
    CHECK(status.code == DMC_ERR_INVALID_ARGUMENT);

    /* 空电机数组 */
    memset(&status, 0, sizeof(status));
    CHECK(dmc_system_create(&dev, 1, NULL, 0, &status) == NULL);
    CHECK(status.code == DMC_ERR_INVALID_ARGUMENT);

    /* 空名字 */
    memset(&status, 0, sizeof(status));
    make_motor(&motor, "", 0x01, DMC_MODE_VEL);
    CHECK(dmc_system_create(&dev, 1, &motor, 1, &status) == NULL);
    CHECK(status.code == DMC_ERR_INVALID_ARGUMENT);

    /* 未知型号 */
    memset(&status, 0, sizeof(status));
    make_motor(&motor, "joint1", 0x01, DMC_MODE_VEL);
    motor.type = 99;
    CHECK(dmc_system_create(&dev, 1, &motor, 1, &status) == NULL);
    CHECK(status.code == DMC_ERR_INVALID_ARGUMENT);

    /* 未知模式 */
    memset(&status, 0, sizeof(status));
    make_motor(&motor, "joint1", 0x01, 0x1234);
    CHECK(dmc_system_create(&dev, 1, &motor, 1, &status) == NULL);
    CHECK(status.code == DMC_ERR_INVALID_ARGUMENT);

    /* 设备下标越界 */
    memset(&status, 0, sizeof(status));
    make_motor(&motor, "joint1", 0x01, DMC_MODE_VEL);
    motor.device_index = 3;
    CHECK(dmc_system_create(&dev, 1, &motor, 1, &status) == NULL);
    CHECK(status.code == DMC_ERR_INVALID_ARGUMENT);

    printf("create validation: ok\n");
}

static void test_system_lifecycle(void) {
    dmc_status_t status;
    dmc_device_desc_t dev;
    dmc_motor_desc_t motors[2];

    memset(&status, 0, sizeof(status));
    make_device(&dev, "dmcnone0");
    make_motor(&motors[0], "joint1", 0x01, DMC_MODE_VEL);
    make_motor(&motors[1], "joint2", 0x02, DMC_MODE_MIT);
    /* 同一通道上 master_id 不能重复，否则反馈帧会撞地址。 */
    motors[1].master_id = 0x11;

    dmc_system_t* system = dmc_system_create(&dev, 1, motors, 2, &status);
    CHECK(system != NULL);
    if (system == NULL) {
        printf("create failed: %s\n", status.message);
        return;
    }

    CHECK(dmc_system_motor_count(system) == 2);

    const char* name = NULL;
    CHECK(dmc_system_motor_name(system, 0, &name, &status) == DMC_OK);
    CHECK(name != NULL && strcmp(name, "joint1") == 0);
    CHECK(dmc_system_motor_name(system, 5, &name, &status) ==
          DMC_ERR_INVALID_ARGUMENT);

    /* 未知电机必须给 InvalidArgument，而不是悄悄返回全 0 状态。 */
    dmc_motor_state_t state;
    memset(&state, 0, sizeof(state));
    CHECK(dmc_system_state(system, "nope", &state, &status) ==
          DMC_ERR_INVALID_ARGUMENT);

    /* 已知电机、没收到过反馈 */
    CHECK(dmc_system_state(system, "joint1", &state, &status) == DMC_OK);
    CHECK(state.valid == 0);
    CHECK(state.online == 0);

    int32_t online = -1;
    CHECK(dmc_system_is_online(system, "joint1", &online, &status) == DMC_OK);
    CHECK(online == 0);

    /* 没 initialize() 之前，控制类接口必须明确报 State，而不是"以为发成功了"。 */
    dmc_command_t command;
    memset(&command, 0, sizeof(command));
    command.mode = DMC_MODE_VEL;
    command.u.vel.velocity = 0.2f;
    CHECK(dmc_system_set_command(system, "joint1", &command, &status) ==
          DMC_ERR_STATE);
    CHECK(status.code == DMC_ERR_STATE);
    CHECK(dmc_system_send(system, &status) == DMC_ERR_STATE);

    /* 不存在的接口：initialize 必须失败而不是崩溃 */
    const int32_t rc = dmc_system_initialize(system, &status);
    CHECK(rc != DMC_OK);
    printf("initialize on missing interface -> %d: %s\n", rc, status.message);
    /* 打开失败后依然处于"未初始化"，控制接口继续报 State。 */
    CHECK(dmc_system_set_command(system, "joint1", &command, &status) ==
          DMC_ERR_STATE);

    /* shutdown / destroy 必须可重复、可空指针调用 */
    CHECK(dmc_system_shutdown(system, &status) == DMC_OK);
    dmc_system_destroy(system);
    dmc_system_destroy(NULL);

    printf("lifecycle: ok\n");
}

int main(void) {
    test_version();
    test_abi();
    test_create_validation();
    test_system_lifecycle();

    if (g_failures == 0) {
        printf("C ABI smoke test: all checks passed\n");
        return 0;
    }
    printf("C ABI smoke test: %d failure(s)\n", g_failures);
    return 1;
}
