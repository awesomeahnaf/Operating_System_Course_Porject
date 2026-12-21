CXX = g++
CXXFLAGS = -Wall -Wextra -O2 -std=c++17
LDFLAGS = -pthread

all: grayscale

grayscale: grayscale.cpp stb_image.h stb_image_write.h
	$(CXX) $(CXXFLAGS) -o grayscale grayscale.cpp $(LDFLAGS)

clean:
	rm -f grayscale
