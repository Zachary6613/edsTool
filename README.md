# edsTool — 纯 C99 的 CANopen EDS 解析库

输入一段 EDS 文件的**字节流**，输出一棵完整描述该文件的**结构体树**（`eds_document_t`）。
无外部依赖，不修改输入缓冲区，所有内存由库自己管理，一次 `eds_document_free()` 全部释放。

## 特性

- 纯 C99，无第三方依赖，可静态链接进嵌入式/上位机工程
- 输入为 `(const void *data, size_t len)`，不要求以 `\0` 结尾，可解析内存中的任意字节流
- 完整保留原始键值（`entries`），同时提供强类型便捷视图（`parameter_name` / `object_type` / `data_type` / `access_type` / `default_value` / `pdo_mapping` / `low_limit` / `high_limit`）
- 支持 `[FileInfo]` `[DeviceInfo]` `[DummyUsage]` `[Comments]` `[MandatoryObjects]` `[OptionalObjects]` `[ManufacturerObjects]`
- 支持对象段 `[1000]` 与子对象段 `[1000sub1]`，子索引按**十六进制**解析（`[1003subA]` → 10）
- 值类型自动识别：有符号十进制、无符号十进制、`0x` 十六进制、浮点、字符串、`$NODEID+0x...` 表达式
- 容错：CRLF / LF、UTF-8 BOM、空行、`;` 整行注释、跨行续写、未知段（原样保留在 `extra_sections`）
- 对象与子对象解析后按索引排序，查找为二分查找
- 内置文本导出与 JSON 导出

## 目录结构

```
include/eds.h        公共 API 与全部结构体定义
src/eds_internal.h   内部工具声明
src/eds_util.c       内存/字符串/数值/值解析/段名分类
src/eds_parse.c      解析器（单遍扫描 + 后处理）
src/eds_free.c       释放
src/eds_query.c      查找、取值转换、类型名表
src/eds_dump.c       文本 / JSON 导出
examples/eds_dump.c  命令行工具
tests/test_eds.c     单元测试
```

## 构建

```sh
make            # 生成 libeds.a 与 eds_dump
make test       # 运行单元测试
```

或使用 CMake：

```sh
cmake -S . -B build && cmake --build build
cd build && ctest --output-on-failure
```

## 用法

```c
#include "eds.h"

eds_document_t *doc = NULL;
eds_error_t     err;

if (eds_parse(data, len, &doc, &err) != EDS_OK) {
    fprintf(stderr, "line %zu: %s (%s)\n", err.line,
            eds_strerror(err.code), err.message);
    return 1;
}

/* 元信息 */
const char *vendor = eds_entry_list_get_str(&doc->device_info, "VendorName");

/* 对象 */
const eds_object_t *o = eds_find_object(doc, 0x1018);
if (o != NULL) {
    printf("%s: %s, %u sub-objects\n", o->parameter_name,
           eds_object_type_name(o->object_type), (unsigned)o->sub_count);
}

/* 子对象 + $NODEID 表达式求值 */
const eds_subobject_t *s = eds_find_subobject_by_index(doc, 0x1400, 1);
uint64_t cob_id = 0;
if (s != NULL && eds_value_resolve_u64(&s->default_value, 1, &cob_id)) {
    printf("COB-ID = 0x%08X\n", (unsigned)cob_id);
}

eds_document_free(doc);
```

命令行：

```sh
./eds_dump slave_X060P.eds        # 人类可读的完整表
./eds_dump -j slave_X060P.eds     # JSON
./eds_dump -q slave_X060P.eds     # 一行摘要
```

## 核心数据结构

| 结构体 | 说明 |
| --- | --- |
| `eds_document_t` | 整张表：各元信息段、全部对象、索引数组、未知段 |
| `eds_object_t` | 一个对象：`index`、原始 `entries`、强类型视图、`subs[]` |
| `eds_subobject_t` | 一个子对象：`subindex`、原始 `entries`、强类型视图 |
| `eds_entry_t` | 一条键值：`key`、原始 `value`、解析后的 `parsed` |
| `eds_value_t` | 值：`kind` + `i64` / `u64` / `f64` / `str` / `expr_offset` |

`entries` 保留文件中出现的**全部**键值（含未知键），因此不会丢失任何信息；
强类型字段只是对 `entries` 的镜像，便于直接使用。

## 错误码

`EDS_OK`、`EDS_ERR_NOMEM`、`EDS_ERR_SYNTAX`、`EDS_ERR_NO_SECTION`、
`EDS_ERR_BAD_INDEX`、`EDS_ERR_BAD_SUBINDEX`、`EDS_ERR_IO`、`EDS_ERR_EMPTY`、
`EDS_ERR_TOO_LARGE`。失败时 `eds_error_t` 给出 1-based 行号与描述。

## 测试

`tests/test_eds.c` 覆盖：最小文档、RECORD + 子对象、`$NODEID` 表达式、
十六进制子索引、负数/十六进制/字符串默认值、Comments 续行、CRLF + BOM、
错误路径、未知段保留，以及 `slave_X060P.eds` 样例（108 对象 / 3 必需 /
88 可选 / 17 厂商 / 5 行注释）。

## License

MIT
