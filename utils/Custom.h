#ifndef CUSTOM_H
#define CUSTOM_H

/**
 * @file Custom.h
 * @author Asteri5m
 * @date 2024-02-07 20:47:57
 * @brief 通用自定义方法
 *
 * UI 相关辅助函数（showMessage / addDropShadowEffect / createHintLabel 等）
 * 已迁移至 QML，此处仅保留与 UI 无关的通用数据结构与工具函数。
 */

#include <QHash>
#include <QList>
#include <QString>

template<typename K, typename V>
class OrderedMap {
public:
    void insert(const K &key, const V &value) {
        if (!hash.contains(key)) { // 确保唯一性
            hash[key] = value;
            order.append(key);
        }
    }

    bool contains(const K &key) const {
        return hash.contains(key);
    }

    V value(const K &key) const {
        return hash.value(key);
    }

    V& operator[](const K &key) {
        return hash[key]; // 返回引用以允许修改
    }

    void remove(const K &key) {
        if (hash.remove(key)) {
            order.removeAll(key);
        }
    }

    void clear() {
        hash.clear();
        order.clear();
    }

    QList<K> keys() const {
        return order;
    }

    QList<V> values() const {
        QList<V> vals;
        for (const K &key : order) {
            vals.append(hash.value(key));
        }
        return vals;
    }

    // 提供迭代器支持
    using iterator = typename QList<K>::iterator;
    using const_iterator = typename QList<K>::const_iterator;

    iterator begin() { return order.begin(); }
    iterator end() { return order.end(); }
    const_iterator begin() const { return order.begin(); }
    const_iterator end() const { return order.end(); }


private:
    QHash<K, V> hash;    // 存储键值对
    QList<K> order;      // 存储插入顺序
};

#include <windows.h>
#include <DbgHelp.h>
#pragma comment(lib, "DbgHelp.lib")

// 获取堆栈信息的辅助函数
inline QString getStackTrace()
{
    QString stackTrace;
    HANDLE process = GetCurrentProcess();
    
    // 初始化符号处理器
    SymInitialize(process, NULL, TRUE);
    
    void* stack[100];  // 最多获取100层堆栈
    WORD frames = CaptureStackBackTrace(0, 100, stack, NULL);
    
    SYMBOL_INFO* symbol = (SYMBOL_INFO*)calloc(sizeof(SYMBOL_INFO) + 256 * sizeof(char), 1);
    symbol->MaxNameLen = 255;
    symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
    
    for(WORD i = 0; i < frames; i++)
    {
        DWORD64 address = (DWORD64)(stack[i]);
        SymFromAddr(process, address, 0, symbol);
        
        DWORD displacement;
        IMAGEHLP_LINE64 line;
        line.SizeOfStruct = sizeof(IMAGEHLP_LINE64);
        
        if(SymGetLineFromAddr64(process, address, &displacement, &line))
        {
            stackTrace += QString("\t%1() at %2:%3\n")
                .arg(QString::fromLocal8Bit(symbol->Name))
                .arg(QString::fromLocal8Bit(line.FileName))
                .arg(line.LineNumber);
        }
        else
        {
            stackTrace += QString("\t%1() at 0x%2\n")
                .arg(QString::fromLocal8Bit(symbol->Name))
                .arg(QString::number(symbol->Address, 16));
        }
    }
    
    free(symbol);
    return stackTrace;
}

#endif // CUSTOM_H
