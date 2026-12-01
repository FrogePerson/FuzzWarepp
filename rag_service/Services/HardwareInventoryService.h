#pragma once

#include <string>

class HardwareInventoryService {
public:
    static bool inspectBoardPdf(const std::string& filePath);//читает файл по url и выводит в лог первую строчку
};