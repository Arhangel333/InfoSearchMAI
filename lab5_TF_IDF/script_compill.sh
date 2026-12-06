g++ -O3 -o $1 "$1.cpp" $(pkg-config --cflags --libs libmongoc-1.0) 
./build_tf_index


##   g++ -O3 -o build_tf_index build_tf_index.cpp $(pkg-config --cflags --libs libmongoc-1.0) ./build_tf_index


## для  теста индекса:

## хоккейн матч
## москв