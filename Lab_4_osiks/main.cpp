#include <iostream>
#include <fstream>
#include <iomanip>
#include <string>
#include <cstdint>

// Вывод MAC-адреса в формате XX:XX:XX:XX:XX:XX
void print_mac(const unsigned char* mac) {
    for (int i = 0; i < 6; i++) {
        std::cout << std::hex << std::setw(2) << std::setfill('0')
            << static_cast<unsigned int>(mac[i]);
        if (i < 5) std::cout << ":";
    }
    std::cout << std::dec;
}

// Вывод IP-адреса в формате X.X.X.X
void print_ip(const unsigned char* ip) {
    for (int i = 0; i < 4; i++) {
        std::cout << static_cast<unsigned int>(ip[i]);
        if (i < 3) std::cout << ".";
    }
}

void process_file(const std::string& filename) {
    std::ifstream file(filename, std::ios::binary);
    if (!file) {
        std::cerr << "Не удалось открыть файл: " << filename << std::endl;
        return;
    }

    int count_total = 0;
    int count_eth_ii = 0; // Ethernet_II
    int count_ip = 0;
    int count_arp = 0;
    int count_rarp = 0;
    int count_novell = 0; // Ethernet_802.3 (NetWare / Novell raw)
    int count_802_2 = 0; // Ethernet_802.2 (обычный)
    int count_snap = 0; // Ethernet_SNAP

    unsigned char header[14];
    int frame_num = 0;

    while (file.read(reinterpret_cast<char*>(header), 14)) {
        frame_num++;
        count_total++;

        // MAC-адреса
        const unsigned char* dst_mac = header;
        const unsigned char* src_mac = header + 6;

        // Поле типа/длины (байты 13 и 14, индексы 12 и 13)
        uint16_t type_or_length = (static_cast<uint16_t>(header[12]) << 8) | static_cast<uint16_t>(header[13]);

        std::cout << "Кадр " << frame_num << std::endl;
        std::cout << "  MAC-адреса: получатель ";
        print_mac(dst_mac);
        std::cout << "; отправитель ";
        print_mac(src_mac);
        std::cout << std::endl;

        int frame_size = 14; // заголовок Ethernet без преамбулы и FCS

        if (type_or_length > 0x05DC) {
            // Кадр Ethernet_II
            count_eth_ii++;
            std::cout << "  Тип: Ethernet_II";

            if (type_or_length == 0x0800) {
                // IPv4
                count_ip++;
                std::cout << " (IPv4)" << std::endl;

                unsigned char ip_header[20];
                if (!file.read(reinterpret_cast<char*>(ip_header), 20)) {
                    std::cerr << "  Ошибка чтения IP-заголовка" << std::endl;
                    break;
                }
                frame_size += 20;

                // Основная информация IP-заголовка
                uint8_t version = (ip_header[0] >> 4) & 0x0F;
                uint8_t ihl = ip_header[0] & 0x0F; // в 32-битных словах
                uint16_t total_length = (static_cast<uint16_t>(ip_header[2]) << 8) |
                    static_cast<uint16_t>(ip_header[3]);
                uint8_t protocol = ip_header[9];
                const unsigned char* src_ip = ip_header + 12;
                const unsigned char* dst_ip = ip_header + 16;

                std::cout << "    Версия: " << static_cast<int>(version)
                    << ", IHL: " << static_cast<int>(ihl)
                    << ", Общая длина: " << total_length
                    << ", Протокол: " << static_cast<int>(protocol) << std::endl;
                std::cout << "    IP-адреса: отправитель ";
                print_ip(src_ip);
                std::cout << ", получатель ";
                print_ip(dst_ip);
                std::cout << std::endl;

                // Пропускаем остаток IP-дейтаграммы (total_length включает заголовок)
                int remaining = total_length - 20;
                if (remaining > 0) {
                    file.seekg(remaining, std::ios::cur);
                    frame_size += remaining;
                }
            }
            else if (type_or_length == 0x0806) {
                // ARP
                count_arp++;
                std::cout << " (ARP)" << std::endl;
                // ARP-пакет фиксированного размера 28 байт
                file.seekg(28, std::ios::cur);
                frame_size += 28;
            }
            else if (type_or_length == 0x8035) {
                count_rarp++;
                std::cout << " (RARP)" << std::endl;
                // RARP-пакет тоже фиксированного размера 28 байт
                file.seekg(28, std::ios::cur);
                frame_size += 28;
            }
            else {
                // Другой тип Ethernet_II из таблицы 4.1
                std::cout << " (EtherType 0x" << std::hex << type_or_length << std::dec << ")" << std::endl;
                // Размер данных неизвестен — останавливаем разбор
                std::cerr << "  Неизвестный EtherType, дальнейший разбор невозможен" << std::endl;
                break;
            }
        }
        else {
            // Поле содержит длину, а не тип, значит кадр 802.3-семейства
            // Читаем первые два байта поля данных
            unsigned char first_two[2];
            if (!file.read(reinterpret_cast<char*>(first_two), 2)) {
                std::cerr << "  Ошибка чтения данных кадра" << std::endl;
                break;
            }
            frame_size += 2;

            if (first_two[0] == 0xFF && first_two[1] == 0xFF) {
                // Ethernet_802.3 для NetWare 3.x
                count_novell++;
                std::cout << "  Тип: Ethernet_802.3 (Novell)" << std::endl;
            }
            else if (first_two[0] == 0xAA && first_two[1] == 0xAA) {
                // Ethernet_SNAP
                count_snap++;
                std::cout << "  Тип: Ethernet_SNAP" << std::endl;
            }
            else {
                // Обычный Ethernet_802.2
                count_802_2++;
                std::cout << "  Тип: Ethernet_802.2" << std::endl;
            }

            // Оставшаяся часть данных: length - 2 байта т.к уже прочитаны
            int remaining = static_cast<int>(type_or_length) - 2;
            if (remaining > 0) {
                file.seekg(remaining, std::ios::cur);
                frame_size += remaining;
            }
        }

        std::cout << "  Размер: " << frame_size << " байт" << std::endl;
        std::cout << std::endl;
    }

    file.close();

    std::cout << "Файл " << filename << std::endl;
    std::cout << "  Всего кадров: " << count_total << std::endl;
    std::cout << "  Ethernet_II: " << count_eth_ii << "  , из них IP: " << count_ip << ", ARP: " << count_arp << ", RARP: " << count_rarp << std::endl;
    std::cout << "  Ethernet_802.3 (Novell): " << count_novell << std::endl;
    std::cout << "  Ethernet_802.2: " << count_802_2 << std::endl;
    std::cout << "  Ethernet_SNAP: " << count_snap << std::endl;
}

int main() {
    setlocale(LC_ALL, "ru");
    std::string filename;
    std::cout << "Имя файла: " << std::endl;
    std::getline(std::cin, filename);

    if (filename.empty()) {
        return 1;
    }

    process_file(filename);
    return 0;
}