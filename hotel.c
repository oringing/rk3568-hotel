#include <stdio.h>

// 假设 show_menu 函数在其他地方定义，为了代码完整性这里补全一个简单的版本
void show_menu() {
    printf("1. 入住\n");
    printf("2. 续住\n");
    printf("3. 退房\n");
    printf("4. 显示所有入住信息\n");
    printf("5. 开门\n");
    printf("6. 退出\n");
}

// 图片上半部分定义的 check_in 函数
void check_in()
{
    printf("入住函数\n");
    printf("请输入入住信息: \n");

    // 获取姓名
    printf("姓名: ");
    char name[20];
    scanf("%s", name);

    // 获取房间号
    printf("房间号: ");
    int room_num;
    scanf("%d", &room_num);

    // 获取天数
    printf("入住天数: ");
    int days;
    scanf("%d", &days);

    // 打印确认信息
    printf("入住信息: \n");
    printf("姓名: %s\n", name);
    printf("房间号: %d\n", room_num);
    printf("入住天数: %d\n", days);
    printf("入住成功! \n");
}

int main()
{
    int flag = 1;
    int choice;

    while (flag)
    {
        show_menu();
        printf("请选择: ");
        scanf("%d", &choice);

        switch (choice)
        {
            case 1:
                // 原代码中注释掉了直接打印，改为了调用函数
                // printf("入住函数\n");
                check_in();
                break;
            case 2:
                printf("续住\n");
                break;
            // 图片截断处之后的代码推测如下（基于上一张图）：
            case 3:
                printf("退房\n");
                break;
            case 4:
                printf("显示所有入住信息\n");
                break;
            case 5:
                printf("开门\n");
                break;
            case 6:
                printf("退出\n");
                flag = 0;
                break;
        }
    }

    return 0;
}