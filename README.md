# Реализация инкрементального копирующего сборщика мусора

Запуск осуществляется посредством следующих команд:
```bash
docker run -i fizruk/stella compile < STELLA_CODE.stella > stella/stella_program.c
cmake -S . -B build 
cmake --build build
./build/myapp
```

Исходное значение `MAX_ALLOC_SIZE` отвечает за размер отдельной половины **from space** == **to space**.
Корректировка выполняется посредством изменения соответствующей строки в `CMakeLists.txt`:
```txt

9:  # add_definitions(-DSTELLA_DEBUG)
10: # add_definitions(-DSTELLA_GC_STATS)
11: # add_definitions(-DSTELLA_RUNTIME_STATS)
12: add_definitions(-DMAX_ALLOC_SIZE=8192)
13:
```

В случае невозможности запуска приложения с выбранным `MAX_ALLOC_SIZE`, будет выброшено соответсвующая ошибка 
экземпляра `std::runtime_error` с сообщением `Out Of Memory`.

## Примеры вывода

Формат вывода команды `print_gc_alloc_stats()`:
```
Garbage collector (GC) statistics:
Total allocated memory: 
         objects - INTEGER 
         bytes - INTEGER 
Maximum residency: 
         object address - INTEGER 
         bytes - INTEGER 
Number of operations: 
         reads - INTEGER
         writes - INTEGER
Number of read barriers: INTEGER
Total number of ended GC cycles: INTEGER
```

Пример вывода команды `print_gc_alloc_stats()`:
```
Garbage collector (GC) statistics:
Total allocated memory: 
         objects - 1003
         bytes - 8192
Maximum residency: 
         object address - 4236320
         bytes - 32
Number of operations: 
         reads - 27
         writes - 0
Number of read barriers: 0
Total number of ended GC cycles: 0
```

Формат вывода команды `print_gc_state()`:
```
Heap state:
	 from space: [ADDRESS;ADDRESS)
	 to space: [ADDRESS;ADDRESS)
Roots:
	 State: [Not running, Running]
	 End: ADDRESS
	 Limit: ADDRESS
From space:
    ADDRESS: size: SIZE tag: TAG_ID fields count: FIELDS_COUNT
    *
To space:
    ADDRESS: size: SIZE tag: TAG_ID fields count: FIELDS_COUNT
    *
    ... 
```

Пример вывода команды `print_gc_state()`:
```
Heap state:
	 from space: [4228064;4236256)
	 to space: [4236256;4244448)
Roots:
	 State: Not running
	 End: 4236544
	 Limit: 4236544
From space:
	0x4083e0: size: 8 tag: 0 fields count: 0  {}
    ...
	0x40a3d0: size: 8 tag: 0 fields count: 0  {}
	0x40a3d8: size: 8 tag: 0 fields count: 0  {}
To space:
	0x40a3e0: size: 16 tag: 1 fields count: 1  {0x4083c0}
	0x40a3f0: size: 16 tag: 1 fields count: 1  {0x40a3e0}
	0x40a400: size: 32 tag: 3 fields count: 3  {0x40a3f0, 0x4083c0, 0x40a420}
	0x40a420: size: 16 tag: 1 fields count: 1  {0x4083c0}
	0x40a430: size: 16 tag: 1 fields count: 1  {0x4033d7}
    ...
	0x40c3d0: size: 8 tag: 0 fields count: 0  {}
	0x40c3d8: size: 8 tag: 0 fields count: 0  {}
```