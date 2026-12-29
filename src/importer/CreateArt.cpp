#define STB_IMAGE_IMPLEMENTATION
#include "CreateArt.h"


void CreateArt::importArt() {
    

    async::spawn(file::pick(file::PickMode::OpenFile, ALLOWED_TYPES_ARTIMPORTER),
        [this](Result<std::optional<asp::fs::Path>> res) {
            if (!res.isErr()) {
                auto opt = res.unwrap();
                if (opt) {
                    this->placeArt(opt.value().string());
                }
                else {
                }
            }
        }
    );
}

// figures out if a colour exists and returns an iterator to it.
std::vector<Entry>::iterator CreateArt::findColour(uint8_t r, uint8_t g, uint8_t b) {
    return std::find_if(ImageColours.begin(), ImageColours.end(),
        [r, g, b, this](const Entry& e)
        {
            return this->comparePixels(e.r, e.g, e.b, r, g, b);
        });
}

// adds a new colour to the vector.
void CreateArt::newColour(uint8_t r, uint8_t g, uint8_t b, int x, int y) {
    Entry nE;
	nE.r = r;
	nE.g = g;
	nE.b = b;
	nE.coords.push_back({ x, y });
    ImageColours.push_back(nE);
}

// adds a new coordinate to an existing colour.
void CreateArt::addToExistingColour(std::vector<Entry>::iterator it, int x, int y) {
	it->coords.push_back({ x, y });
}

// checks if the colour exists in the vector.
bool CreateArt::isColourPresent(std::vector<Entry>::iterator it, int x, int y) {
    return std::any_of(it->coords.begin(), it->coords.end(),
        [x, y](const Cord& coord) {
            return (coord.x == x) && (coord.y == y);
		});
}

// creates a string of text that will be placed in the level.
// 1 object is made per colour.
std::string CreateArt::makeColourString(std::vector<Entry>::iterator it) {
    std::string out;
    for (int y = height - 1; y >= 0; --y) {
        for (int x = 0; x < width; ++x) {
            if (isColourPresent(it, x, y)) out += "X";
			else out += "  ";
        }
		out += '\n';
    }
	return out;
}

// places the art, will choose a specific method base on settings
void CreateArt::placeArt(std::string const& p) {

    std::string jsonCheck = p.size() >= 5 ? p.substr(p.size() - 5) : p;
    if (jsonCheck == ".json") {
        geode::createQuickPopup(
            "Error",
            "You cannot use a JSON file with this mod. Would you like to use Geometrize2GD which does allow for JSON files?",
            "No", "Yes",
            [](auto, bool btn2) {
                if (btn2) {
					openInfoPopup("grian.geometrize2gd");
                }
            }
        );
		return;
    }

    
    objInLevel.str("");
	objInLevel.clear();

    // gets image data
    data = stbi_load(p.c_str(), &width, &height, &channels, 0);

    // if data doesnt exist or doesnt work
    if (!data) {
        geode::createQuickPopup(
            "Error",
            "Failed to load image! \nError: " + (std::string)stbi_failure_reason()
            +"\nIf your art refuses to import then join my discord to get help and make sure to send this error message.\nFile path: " + p,
            "OK", "Get help",
            [](auto, bool btn2) {
                if (btn2) {
                    web::openLinkInBrowser("https://celestialgecko.github.io/discord/");
                }
            }
        );
        stbi_image_free(data);
        data = nullptr;
        return;
    }

    // checks the size or if the size limit is on
    if ((width * height > sizeLimit) && !limitSize) {
        FLAlertLayer::create("Error", "Image cannot be bigger than " + std::to_string(sizeLimit) + ".\nChange this in the settings menu.", "OK")->show();
        stbi_image_free(data);
        data = nullptr;
        return;
    }

    // a simple optimisation that makes use of the different sized pixels
    if (basic == "Basic Optimisation" && !useOldPixel) {
		basicOptimiseImport(p);
    }
    // scales the objects on the x and y to fit the area
    else if (basic == "Scale Optimisation") {
        if (backgroundOp) optimiseJPG();
		scaleOptimiseImport(p);
    }
    // just places the pixels without any fancy optimisation
    else {
        simpleImport(p);
    }
}

// just a normal import with none of this woke optimisation stuff
void CreateArt::simpleImport(std::string const& p) {
    float const startX = obj->getPositionX();
    float const startY = obj->getPositionY();
    std::string objString;

    for (int y = height - 1; y >= 0; --y) {
        for (int x = 0; x < width; ++x) {
            // gets the index for the current pixel being looked at
            int const pixelIndex = (y * width + x) * channels;
            // gets alpha
            uint8_t const alpha = (channels == 4) ? data[pixelIndex + 3] : 255;
            // doesnt place anything if empty
            if (alpha == 0)continue;
            std::string objColour;
            formatHSV(data[pixelIndex], data[pixelIndex + 1], data[pixelIndex + 2], objColour);
            // adds object to the string
            if (useOldPixel) {
                objInLevel << "1," << oldPixelObjID << ",2," << startX + x * (scale + 2.5f) << ",3," <<
                    startY - y * (scale + 2.5f) << ",21," << colourChannel << ",41,1,43," <<
                    objColour << ",25," << zOrder << ",32," << objSize / 5 << ";";
            }
            else {
                objInLevel << "1," << pixelObjID << ",2," << startX + x * scale << ",3," <<
                    startY - y * scale << ",21," << colourChannel << ",41,1,43," <<
                    objColour << ",25," << zOrder << ",32," << objSize << ";";
            }
        }
    }
    // removes the last ;
    objString = objInLevel.str();
    objString.pop_back();
    // adds the new objects to the level and then prompts the user
    LevelEditorLayer* editorLayer = LevelEditorLayer::get();
    editorLayer->createObjectsFromString(objString.c_str(), true, true);
    FLAlertLayer::create("Success!", "Art was imported", "OK")->show();
    stbi_image_free(data);
    data = nullptr;
    // this is too scary for me not to check
    closeMenu();
}

// basic optimisation using 4 different pixel objects from the pixel art tab
void CreateArt::basicOptimiseImport(const std::string& p) {
    float const startX = obj->getPositionX();
    float const startY = obj->getPositionY();
    std::string objString;

    // used to determine if a pixel should be placed
    std::vector<std::vector<bool>> placed(height, std::vector<bool>(width, false));

    for (int y = height - 1; y >= 0; --y) {
        for (int x = 0; x < width; ++x) {
            if (placed[y][x]) continue;
            // gets the index for the current pixel being looked at
            int const pixelIndex = (y * width + x) * channels;
            // gets alpha
            uint8_t const alpha = (channels == 4) ? data[pixelIndex + 3] : 255;
            // doesnt place anything if empty
            if (alpha == 0)continue;

            // decides which pixel fits the best
            int const pixelType = bestFit(placed, data, x, y, channels, width, height);

            // gets the colour in GD format
            std::string objColour;
            formatHSV(data[pixelIndex], data[pixelIndex + 1], data[pixelIndex + 2], objColour);

            // places the object depending on which one works the best
            switch (pixelType) {
            case 3097:
                objInLevel << "1," << pixelType << ",2," << startX + x * scale << ",3," <<
                    startY - y * scale << ",21," << colourChannel << ",41,1,43," <<
                    objColour << ",25," << zOrder << ",32," << objSize << ";";;
                break;
            case 3094:
                objInLevel << "1," << pixelType << ",2," << (startX + x * scale) + 2.5f << ",3," <<
                    (startY - y * scale) + 2.5f << ",21," << colourChannel << ",41,1,43," <<
                    objColour << ",25," << zOrder << ",32," << objSize * 2.0f << ";";;
                break;
            case 3093:
                objInLevel << "1," << pixelType << ",2," << (startX + x * scale) + 5.0f << ",3," <<
                    (startY - y * scale) + 5.0f << ",21," << colourChannel << ",41,1,43," <<
                    objColour << ",25," << zOrder << ",32," << objSize * 3.0f << ";";;
                break;
            case 3092:
                objInLevel << "1," << pixelType << ",2," << (startX + x * scale) + 12.5f << ",3," <<
                    (startY - y * scale) + 12.5f << ",21," << colourChannel << ",41,1,43," <<
                    objColour << ",25," << zOrder << ",32," << objSize * 6.0f << ";";;
                break;
            }
        }
    }
    // removes the last ;
    objString = objInLevel.str();
    objString.pop_back();
    // adds the new objects to the level and then prompts the user
    LevelEditorLayer* editorLayer = LevelEditorLayer::get();
    editorLayer->createObjectsFromString(objString.c_str(), true, true);
    FLAlertLayer::create("Success!", "Art was imported", "OK")->show();
    stbi_image_free(data);
    data = nullptr;
    // this is too scary for me not to check
    closeMenu();
}

// simple method to find the most common colour and then place it in the background
void CreateArt::optimiseJPG() {
	// calculates the frequency of each colour in the image
    std::unordered_map<uint32_t, size_t> freq;
    for (int i = 0; i < width * height; i++) {
        freq[(data[i * channels] << 16) | (data[i * channels + 1] << 8) | data[i * channels + 2]]++;
    }

    size_t bestCount = 0;
    uint32_t bestCol = 0;

	// finds the most common colour
    for (auto& [col, count] : freq) {
        if (count > bestCount) {
            bestCol = col;
            bestCount = count;
        }
    }
	// re shifts the colour back into rgb format
    Mr = (bestCol >> 16) & 0xFF;
    Mg = (bestCol >> 8) & 0xFF;
    Mb = bestCol & 0xFF;

    std::string objColour;

	// gets the colour in GD format
    formatHSV(Mr, Mg, Mb, objColour);

    // places the pixel that was chosen
    if (useOldPixel) {
        objInLevel << "1," << oldLargePixelObjID << ",2," << obj->getPositionX() + width * scale / 2 << ",3," <<
            obj->getPositionY() - height * scale / 2 + scale << ",21," << colourChannel << ",41,1,43," <<
            objColour << ",25," << zOrder - 2 << ",128," << (objSize / 30) * width
            << ",129," << (objSize / 30) * height << ";";

    }
    else {

        objInLevel << "1," << largePixelObjID << ",2," << obj->getPositionX() + width * scale / 2 << ",3," <<
            obj->getPositionY() - height * scale /  2 + scale << ",21," << colourChannel << ",41,1,43," <<
            objColour << ",25," << zOrder - 2 << ",128," << width * scale
            << ",129," << height * scale << ";";
    }
}

// uses scaling to optimise the art
void CreateArt::scaleOptimiseImport(std::string const& p) {
    float const startX = obj->getPositionX();
    float const startY = obj->getPositionY();
    std::string objString;

    // used to determine if a pixel should be placed
    std::vector<std::vector<bool>> placed(height, std::vector<bool>(width, false));
    for (int y = height - 1; y >= 0; --y) {
        for (int x = 0; x < width; ++x) {
            if (placed[y][x]) continue;
            // gets the index for the current pixel being looked at
            int const pixelIndex = (y * width + x) * channels;
            // gets alpha
            uint8_t const alpha = (channels == 4) ? data[pixelIndex + 3] : 255;
            // doesnt place anything if empty
            if (alpha == 0)continue;

            if (backgroundOp) {
                if (comparePixels(Mr, Mg, Mb, data[pixelIndex], data[pixelIndex + 1], data[pixelIndex + 2])) {
                    placed[y][x] = true;
                    continue;
                }
            }

            // gets the 2 offsets used to determine the size and pixel pos
            int scaleX = scalePixX(placed, data, x, y, channels, width, height);
            int scaleY = scalePixY(placed, data, x, y, channels, width, height, scaleX);

            // gets the colour in GD format
            std::string objColour;
            formatHSV(data[pixelIndex], data[pixelIndex + 1], data[pixelIndex + 2], objColour);

            float const xSize = scale * scaleX;
            float const ySize = scale * scaleY;

            // places the pixel that was chosen
            if (useOldPixel) {
                objInLevel << "1," << oldLargePixelObjID << ",2," << startX + x * scale + xSize / 2 << ",3," <<
                    startY - y * scale + ySize / 2 << ",21," << colourChannel << ",41,1,43," <<
                    objColour << ",25," << zOrder << ",128," << (objSize / 30) * scaleX
                    << ",129," << (objSize / 30) * scaleY << ";";
            }
            else {

                objInLevel << "1," << largePixelObjID << ",2," << startX + x * scale + xSize / 2 << ",3," <<
                    startY - y * scale + ySize / 2 << ",21," << colourChannel << ",41,1,43," <<
                    objColour << ",25," << zOrder << ",128," << xSize
                    << ",129," << ySize << ";";
            }
        }
    }

    // removes the last ;
    objString = objInLevel.str();
    objString.pop_back();
    // adds the new objects to the level and then prompts the user
    LevelEditorLayer* editorLayer = LevelEditorLayer::get();
    editorLayer->createObjectsFromString(objString.c_str(), true, true);
    FLAlertLayer::create("Success!", "Art was imported", "OK")->show();
    stbi_image_free(data);
    data = nullptr;
    // this is too scary for me not to check
    closeMenu();
}

// scales on the x
int CreateArt::scalePixX(std::vector<std::vector<bool>>& p, unsigned char const* data, int px, int py, int ch, int wid, int hi) {
    int const refPix = (py * wid + px) * ch;
	bool fits = true;
	int off = 1;
    // will loop until it cant place an extra pixel or reaches the width
    do {
        // checks if on the width
        if (px + off >= wid) {
			fits = false;
        }
        else {
            // compares and then offsets if pixel is close enough
            if (comparePixels(data, refPix, (py * wid + px + off) * ch)) {
                p[py][px + off] = true;
                ++off;
            }
            else {
                fits = false;
            }
        }
    } while (fits);
    //sets the original as placed
	p[py][px] = true;
	return off;
}

// scales on the y
int CreateArt::scalePixY(std::vector<std::vector<bool>>& p, unsigned char const* data, int px, int py, int ch, int wid, int hi, int xScale) {
    int const refPix = (py * wid + px) * ch;
	bool fits = true;
	int off = 1;
    // will loop until out of range or is unable to place another layer
	do {
		if (py - off <= 0) {
			fits = false;
		}
        else {
            // loops through the pixels for a given row
            // if 1 pixel doesnt match then this layer cannot be filled
            for (int i = 0; i < xScale && fits; ++i) {
                if (!comparePixels(data, refPix, ((py - off) * wid + px + i) * ch)) {
                    fits = false;
                }
            }
			// if it fits then we mark all the spaces as placed
            // we also move the offset down to check the next row
            if (fits) {
                for (int i = 0; i < xScale; ++i) {
                    p[py - off][px + i] = true;
                }
                ++off;
            }
        }
	} while (fits);
    return off;
}

// finds the best pixel object to reduce object count
int CreateArt::bestFit(std::vector<std::vector<bool>>& p, const unsigned char* data, int px, int py, int ch, int wid, int hi) {
    int const referencePixel = (py * wid + px) * ch;
    // storing the variations for the pixels in a array
    std::vector<int> const pixelSizes = { 1, 2, 3, 6 };
    std::vector<int> const pixelObjIDs = { pixelObjID, medPixelObjID, bigPixelObjID, largePixelObjID };

	// loops throught the pixel sizes
    for (int i = 0; i < pixelSizes.size(); ++i) {
        bool fits = true;

        // Check if the pixel block fits within image boundaries
        if (px + pixelSizes[i] > wid || py - pixelSizes[i] + 1 < 0) {
            fits = false;
        }

		// checks if the pixels in the the block are close to the reference
        if (fits) {
            for (int y = py; y >= py - pixelSizes[i] + 1 && fits; --y) {
                for (int x = px; x < px + pixelSizes[i] && fits; ++x) {
                    if (!comparePixels(data, referencePixel, (y * wid + x) * ch)) {
                        fits = false;
                    }
                }
            }
        }

        // if the larger pixel doesnt fit then it will place the next best one
        if (!fits) {
            // gets the pixel that will be placed, if this is the first loop then we just place the small one
            int const sizeP = (i == 0) ? 1 : pixelSizes[i - 1];
            int const returnID = (i == 0) ? pixelObjID : pixelObjIDs[i - 1];

            // marks the pixels as placed
            for (int y = 0; y < sizeP; ++y) {
                for (int x = 0; x < sizeP; ++x) {
                    p[py - y][px + x] = true;
                }
            }
            return returnID;
        }
    }

    // this is for the largest pixel, marks them as placed
    for (int y = 0; y < pixelSizes.back(); ++y) {
        for (int x = 0; x < pixelSizes.back(); ++x) {
            p[py - y][px + x] = true;
        }
    }
    return pixelObjIDs.back();
}

// compares 2 pixels
// true if they are the same
bool CreateArt::comparePixels(const unsigned char*& data, int p1, int p2) const {
    // now takes into account alpha.
    uint8_t const a1 = (channels == 4) ? data[p1 + 3] : 255;
    uint8_t const a2 = (channels == 4) ? data[p2 + 3] : 255;
    return (std::abs(data[p1] - data[p2]) <= tolerance)
        && (std::abs(data[p1 + 1] - data[p2 + 1]) <= tolerance)
        && (std::abs(data[p1 + 2] - data[p2 + 2]) <= tolerance)
        && (std::abs(a1 - a2) <= tolerance);
}
// same as other one but take in the individual channels - assumes alpha is not being used currently
bool CreateArt::comparePixels(uint8_t r1, uint8_t g1, uint8_t b1, uint8_t r2, uint8_t g2, uint8_t b2) const {
    return (std::abs(r1 - r2) <= tolerance)
        && (std::abs(g1 - g2) <= tolerance)
        && (std::abs(b1 - b2) <= tolerance);
}



// formats the hasv values in a way that GD can understand
void CreateArt::formatHSV(float r, float g, float b, std::string& objColour) const {
	RGBtoHSV(r, g, b);
    g = (g * 100) / 100;
    b = (b * 100) / 100;

	// formats the HSV values into a string
	objColour = std::to_string(r) + "a" + std::to_string(g)
        + "a" + std::to_string(b) + "a" + "1a1";
}

// faster version that I made for university
void CreateArt::RGBtoHSV(float& r, float& g, float& b) const {
    // need them to be between 1 and 0
    r /= 255.0f;
    g /= 255.0f;
    b /= 255.0f;

    // gets the largest, smallest and the difference
    float max = (std::max)(r, (std::max)(g, b));

    float min = (std::min)(r, (std::min)(g, b));

    float del = max - min;
    float hue = 0.0f, sat = 0.0f, vibe = max;
    // calculates the rest of the values (sat and hue)
    // when delta is 0 the the brightness is 0 so black
    if (del > 0.0f) {
        sat = del / max;
        // checks which colour is the highest
        // between -60 and 60 
        if (max == r) hue = 60.0f * ((g - b) / del);
        // between 60 and 180 
        else if (max == g) hue = 60.0f * (((b - r) / del) + 2.0f);
        // 180 to 300
        else hue = 60.0f * (((r - g) / del) + 4.0f);
    }
    // this is for the red so that the negative value converts to being between 300 and 360
    if (hue < 0.0f) hue += 360.0f;
    hue = ((static_cast<int>(hue) + 180) % 360) - 180;
    // for some reason hue 0 is weird
    if (hue == 0.0f) hue++;
    r = hue;
    g = sat;
    b = vibe;
}

// updates settings while in editor
void CreateArt::updateSettings() {
	limitSize = Mod::get()->getSettingValue<bool>("Disable-limit");
	sizeLimit = Mod::get()->getSettingValue<int>("Size-limit");
	colourChannel = Mod::get()->getSettingValue<int>("Colour-channel");
	useOldPixel = Mod::get()->getSettingValue<bool>("Use-OlderObjects");
	tolerance = Mod::get()->getSettingValue<int>("Tolerance");
    basic = Mod::get()->getSettingValue<std::string>("Optimise-Type");
}

// places each object, 1 object per colour.
//void CreateArt::makeTextString() {
//    for(auto it = ImageColours.begin(); it != ImageColours.end(); ++it) {
//        std::string objColour;
//        formatHSV(it->r, it->g, it->b, objColour);
//        std::string text = makeColourString(it);
//        objInLevel << "1,914,2," << obj->getPositionX() << ",3," <<
//            obj->getPositionY() << ",31,"<< base64Encode(text) << ",488,-28," <<
//            "41,1,43," << objColour << ",25," << zOrder - 1 << ";";
//	}
//}

//void CreateArt::placeTextObj(const std::string& p) {
//	std::string objString;
//    std::string Text = "";
//    std::vector<Entry>::iterator currentCol;
//
//    //data = stbi_load(p.c_str(), &width, &height, &channels, 0);
//    // if data doesnt exist or doesnt work
//    if (!data) {
//        geode::createQuickPopup(
//            "Error",
//            "Failed to load image!\nIf your art refuses to import then join my discord to get help and make sure to send this error message.\nFile path: " + p,
//            "OK", "Get help",
//            [](auto, bool btn2) {
//                if (btn2) {
//                    web::openLinkInBrowser("https://celestialgecko.github.io/discord/");
//                }
//            }
//        );
//        stbi_image_free(data);
//        data = nullptr;
//        return;
//    }
//
//    for (int y = height - 1; y >= 0; --y) {
//        for (int x = 0; x < width; ++x) {
//
//			uint8_t tR = data[(y * width + x) * channels];
//			uint8_t tG = data[(y * width + x) * channels + 1];
//			uint8_t tB = data[(y * width + x) * channels + 2];
//
//			currentCol = findColour(tR, tG, tB);
//            if(currentCol == ImageColours.end()) {
//                newColour(tR, tG, tB, x, y);
//            }
//            else {
//                addToExistingColour(currentCol, x, y);
//			}
//        }
//    }
//
//	makeTextString();
//
//    objString = objInLevel.str();
//    objString.pop_back();
//
//    //// adds the new objects to the level and then prompts the user
//    LevelEditorLayer* editorLayer = LevelEditorLayer::get();
//    editorLayer->createObjectsFromString(objString.c_str(), true, true);
//    FLAlertLayer::create("Success!", "Art was imported", "OK")->show();
//
//    stbi_image_free(data);
//    data = nullptr;
//	ImageColours.clear();
//    // this is too scary for me not to check
//    closeMenu();
//
//}


// encodes a string to base 64, used for GD text objects
//std::string CreateArt::base64Encode(const std::string& in) const {
//    std::string out;
//    int val = 0, valb = -6;
//    for (unsigned char c : in) {
//        val = (val << 8) + c;
//        valb += 8;
//        while (valb >= 0) {
//            out.push_back(base64Char[(val >> valb) & 0x3F]);
//            valb -= 6;
//        }
//    }
//    if (valb > -6) out.push_back(base64Char[((val << 8) >> (valb + 8)) & 0x3F]);
//    while (out.size() % 4) out.push_back('=');
//    return out;
//}