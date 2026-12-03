g++ -O3 -o $1 "$1.cpp" $(pkg-config --cflags --libs libmongoc-1.0)

##   g++ -O3 -o build_compressed_index build_compressed_index.cpp $(pkg-config --cflags --libs libmongoc-1.0)