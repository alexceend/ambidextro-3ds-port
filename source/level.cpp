#include <stdio.h>

#include "assets_loader.h"
#include "enum.h"
#include "game_constants.h"
#include "game_structs.h"
#include "level.h"
#include "pause.h"
#include "physics.h"
#include "scene.h"
#include "texture.h"
#include "timer.h"
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <list>
#include <sstream>
#include <string>

#define GRID_COLS (SCREEN_WIDTH / TILE_SIZE)
#define GRID_ROWS (SCREEN_HEIGHT / TILE_SIZE)

#define LEVEL_WIDTH 28
#define LEVEL_HEIGHT 16

#define EMPTY_TILE -1

static C3D_RenderTarget *top = NULL;
static C3D_RenderTarget *bottom = NULL;
const char *debugString = NULL;

FooDraw fooDrawInstance;

bool paused = false;
bool won = false;

float purple_desired_angle = 0.0f;
float yellow_desired_angle = 0.0f;

typedef enum {
  TILE_EMPTY = -1,
  TILE_FLOOR_SLAB = 0,
  TILE_FLOOR_HALF_BLOCK = 1,
  TILE_FLOOR = 2,
  TILE_FLOOR_HALF_BLOCK_UP = 3,
  TILE_ONE_WAY_SLAB_DOWN = 4,
  TILE_ONE_WAY_SLAB_MIDDLE = 5,
  TILE_ONE_WAY_SLAB_UP = 6,
  TILE_WALL = 15,
  TILE_STAIR_UP_LEFT = 47,
  TILE_STAIR_UP_RIGHT = 46,
} TileType;

std::map<TileType, TileInfo> tile = {

    {TILE_WALL, {0.0f, 0.0f, Rectangle{14.0f, 14.0f}, PASS_NONE}},
    {TILE_FLOOR_SLAB, {0.0f, 12.0f, Rectangle{14.0f, 3.0f}, PASS_NONE}},
    {TILE_FLOOR_HALF_BLOCK, {0.0f, 7.0f, Rectangle{14.0f, 7.0f}, PASS_NONE}},
    {TILE_FLOOR, {0.0f, 0.0f, Rectangle{14.0f, 14.0f}, PASS_NONE}},
    {TILE_FLOOR_HALF_BLOCK_UP, {0.0f, 0.0f, Rectangle{14.0f, 7.0f}, PASS_NONE}},

    {TILE_ONE_WAY_SLAB_DOWN,
     {0.0f, 10.5f, Rectangle{14.0f, 3.5f}, PASS_BOTTOM}},
    {TILE_ONE_WAY_SLAB_MIDDLE,
     {0.0f, 5.25f, Rectangle{14.0f, 3.5f}, PASS_BOTTOM}},
    {TILE_ONE_WAY_SLAB_UP, {0.0f, 0.0f, Rectangle{14.0f, 3.5f}, PASS_BOTTOM}},

    {TILE_STAIR_UP_LEFT,
     {0.0f, 0.0f, Triangle{{{0, 0}, {14, 0}, {0, 14}}}, PASS_NONE}},

    {TILE_STAIR_UP_RIGHT,
     {0.0f, 0.0f, Triangle{{{0, 0}, {14, 0}, {14, 14}}}, PASS_NONE}}};

typedef struct {
  int spawnX;
  int spawnY;
} Spawn;

typedef struct {
  int8_t tiles[LEVEL_HEIGHT][LEVEL_WIDTH];
  Spawn spawns[2];
  int time_limit;
} Level;

std::list<Block *> blockList;
Level level;
bool showDebug = true;

static C2D_TextBuf textBuf;
static C2D_Font font;

static C2D_Text levelLabel;
static C2D_Text retriesLabel;
static C2D_Text debugLabel;

static C2D_Image hourGlass;
static C2D_Image hourGlassBorder;

static float initialTime = 0.0f;

static int lastTimeShown = -1;

char debug_buffer[50];

using namespace std;

bool loadLevelFromFile(ifstream *file, Level *level) {

  if (!file) {
    printf("ERROR: Could not open level file\n");
    return false;
  }

  int i = 0;
  string line;

  while (getline(*file, line) && i < LEVEL_HEIGHT) {
    std::stringstream ss(line);
    int tile;
    int j = 0;
    while (ss >> tile && j < LEVEL_WIDTH) {
      switch (tile) {
      case -1:
        level->tiles[i][j] = TILE_EMPTY;
        break;
      case 0:
        level->tiles[i][j] = TILE_FLOOR_SLAB;
        break;
      case 1:
        level->tiles[i][j] = TILE_FLOOR_HALF_BLOCK;
        break;
      case 2:
        level->tiles[i][j] = TILE_FLOOR;
        break;
      case 3:
        level->tiles[i][j] = TILE_FLOOR_HALF_BLOCK_UP;
        break;
      case 4:
        level->tiles[i][j] = TILE_ONE_WAY_SLAB_DOWN;
        break;
      case 5:
        level->tiles[i][j] = TILE_ONE_WAY_SLAB_MIDDLE;
        break;
      case 6:
        level->tiles[i][j] = TILE_ONE_WAY_SLAB_UP;
        break;
      case 15:
        level->tiles[i][j] = TILE_WALL;
        break;
      case 46:
        level->tiles[i][j] = TILE_STAIR_UP_RIGHT;
        break;
      case 47:
        level->tiles[i][j] = TILE_STAIR_UP_LEFT;
        break;
      default:
        level->tiles[i][j] = TILE_EMPTY;
        break;
      }
      j++;
    }
    i++;
  }
  return i == LEVEL_HEIGHT;
}

void initialize_staff_fixture(Wizard *wizard) {
  for (b2Fixture *fixture = wizard->body->GetFixtureList(); fixture;
       fixture = fixture->GetNext()) {
    if (fixture->GetUserData().pointer != 0) {
      Entity *entity =
          reinterpret_cast<Entity *>(fixture->GetUserData().pointer);
      if (entity->entity_type == STAFF_) {
        loadStaffHitbox(wizard->staff.body->GetPosition().x +
                            wizard->staff.staff_position.offset_x,
                        wizard->staff.body->GetPosition().y +
                            wizard->staff.staff_position.offset_y,
                        &wizard->staff);
      }
    }
  }
}

void loadPhysics() {
  b2Vec2 gravity(0.0f, 9.8);
  world = createWorld(gravity);
  world->SetContactListener(&contactListener);
  world->SetDebugDraw(&fooDrawInstance);

  for (int i = 0; i < LEVEL_HEIGHT; i++) {
    for (int j = 0; j < LEVEL_WIDTH; j++) {
      if (level.tiles[i][j] != TILE_EMPTY) {
        Block *block = new Block;
        block->row = i;
        block->col = j;

        TileType type = static_cast<TileType>(level.tiles[i][j]);

        TileInfo &info = tile.at(type);

        blockList.push_front(block);

        loadStaticObject(getAtlasTexture(atlas_dungeon, level.tiles[i][j]),
                         block, info);
      }
    }
  }

  loadWizardHitbox(level.spawns[0].spawnX, level.spawns[0].spawnY,
                   &purpleWizard);
  loadWizardHitbox(level.spawns[1].spawnX, level.spawns[1].spawnY,
                   &yellowWizard);
}

void updateLevelText() {
  char levelString[8];
  snprintf(levelString, sizeof(levelString), "%03d/100", currentLevel);
  C2D_TextFontParse(&levelLabel, font, textBuf, levelString);
  C2D_TextOptimize(&levelLabel);
}

void updateRetriesText() {
  char retriesString[8];
  snprintf(retriesString, sizeof(retriesString), "%d", retries);
  C2D_TextFontParse(&retriesLabel, font, textBuf, retriesString);
  C2D_TextOptimize(&retriesLabel);
}

void updateDebugText() {
  if (debugString != NULL) {
    C2D_TextFontParse(&debugLabel, font, textBuf, debugString);
    C2D_TextOptimize(&debugLabel);
  }
}

void updateHUD() {
  int remaining = levelTimer.getRemainingTimeInSeconds();

  if (remaining != lastTimeShown) {
    lastTimeShown = remaining;

    C2D_TextBufClear(textBuf);

    updateLevelText();
    updateRetriesText();
    updateDebugText();
  }
}

bool levelInit(C3D_RenderTarget *targetTop, C3D_RenderTarget *targetBottom) {
  top = targetTop;
  bottom = targetBottom;

  string filePath = "romfs:levels/level" + to_string(currentLevel) + ".txt";

  ifstream file(filePath);

  loadLevelFromFile(&file, &level);

  // Set spawn points for entities and time limit
  string line;
  while (getline(file, line)) {
    int col, row;
    int time_limit;
    if (line.find("spawnPurple") != string::npos) {
      sscanf(line.c_str(), "spawnPurple %d %d", &col, &row);
      level.spawns[0].spawnX = col * TILE_SIZE + OFFSET_X;
      level.spawns[0].spawnY = row * TILE_SIZE + OFFSET_Y;
    } else if (line.find("spawnYellow") != string::npos) {
      sscanf(line.c_str(), "spawnYellow %d %d", &col, &row);
      level.spawns[1].spawnX = col * TILE_SIZE + OFFSET_X;
      level.spawns[1].spawnY = row * TILE_SIZE + OFFSET_Y;
    } else if (line.find("time") != string::npos) {
      sscanf(line.c_str(), "time %d", &time_limit);
      if (time_limit > 0) {
        level.time_limit = time_limit;
        levelTimer.reset(level.time_limit);
        initialTime = static_cast<float>(level.time_limit);
      } else {
        level.time_limit = TIME_INFINITE;
        levelTimer.stop();
        initialTime = 0.0f;
      }
    }
  }

  textBuf = C2D_TextBufNew(256);
  font = C2D_FontLoad("romfs:/fonts/byte_bounce/bytebounce.medium.bcfnt");

  hourGlass = getAtlasTexture(props_16, 0);
  hourGlassBorder = getAtlasTexture(props_16, 63);

  updateHUD();

  loadPhysics();

  pauseInit(targetTop, targetBottom);

  return true;
}

void levelCleanup() {
  for (Block *block : blockList) {
    delete block;
  }
  blockList.clear();

  if (purpleWizard.body) {
    world->DestroyBody(purpleWizard.body);
    purpleWizard.body = NULL;
  }
  if (yellowWizard.body) {
    world->DestroyBody(yellowWizard.body);
    yellowWizard.body = NULL;
  }
  if (world) {
    world.reset();
  }
  top = NULL;
  bottom = NULL;
}

void updateWizard(Wizard *wizard) {
  float desired_angle =
      wizard->x_flip ? yellow_desired_angle : purple_desired_angle;
  wizard->entity.entity_animation.object->position.x =
      metersToPixels(wizard->body->GetPosition().x);
  wizard->entity.entity_animation.object->position.y =
      metersToPixels(wizard->body->GetPosition().y);
  wizard->staff.entity.entity_animation.object->position.x =
      metersToPixels(wizard->body->GetPosition().x +
                     pixelsToMeters(wizard->staff.staff_position.offset_x));
  wizard->staff.entity.entity_animation.object->position.y =
      metersToPixels(wizard->body->GetPosition().y +
                     pixelsToMeters(wizard->staff.staff_position.offset_y));
  wizard->staff.entity.entity_animation.object->rotation = desired_angle;

  wizard->staff.body->SetTransform(
      {wizard->body->GetPosition().x +
           pixelsToMeters(wizard->staff.staff_position.offset_x),
       wizard->body->GetPosition().y +
           pixelsToMeters(wizard->staff.staff_position.offset_y)},
      desired_angle);
}

Scene levelUpdate(u32 kDown) {
  if (paused) {
    return pauseUpdate(kDown);
  }
  if (won) {
    won = false;
    return SCENE_TRANSITION;
  }
  debugString = to_string(purpleWizard.num_foot_contacts).c_str();
  updatePhysics();

  updateWizard(&purpleWizard);
  updateWizard(&yellowWizard);

  update_object(purpleWizard.entity.entity_animation.object,
                purpleWizard.entity.entity_animation
                    .animation_map[purpleWizard.entity.entity_animation
                                       .sprite_info.currentAnimationType]);
  update_object(yellowWizard.entity.entity_animation.object,
                yellowWizard.entity.entity_animation
                    .animation_map[yellowWizard.entity.entity_animation
                                       .sprite_info.currentAnimationType]);
  update_object(purpleWizard.staff.entity.entity_animation.object,
                purpleWizard.staff.entity.entity_animation
                    .animation_map[purpleWizard.staff.entity.entity_animation
                                       .sprite_info.currentAnimationType]);
  update_object(yellowWizard.staff.entity.entity_animation.object,
                yellowWizard.staff.entity.entity_animation
                    .animation_map[yellowWizard.staff.entity.entity_animation
                                       .sprite_info.currentAnimationType]);

  updateHUD();

  return SCENE_LEVEL;
}

void FooDraw::DrawSolidPolygon(const b2Vec2 *vertices, int32 vertexCount,
                               const b2Color &color) {
  u32 fillColor = C2D_Color32f(color.r, color.g, color.b, 0.5f);
  u32 lineColor = C2D_Color32f(color.r, color.g, color.b, 1.0f);

  b2Vec2 pixels[b2_maxPolygonVertices];
  for (int32 i = 0; i < vertexCount; i++) {
    pixels[i].x = metersToPixels(vertices[i].x);
    pixels[i].y = metersToPixels(vertices[i].y);
  }

  for (int32 i = 1; i < vertexCount - 1; i++) {
    C2D_DrawTriangle(pixels[0].x, pixels[0].y, fillColor, pixels[i].x,
                     pixels[i].y, fillColor, pixels[i + 1].x, pixels[i + 1].y,
                     fillColor, 0.0f);
  }

  for (int32 i = 0; i < vertexCount; i++) {
    const b2Vec2 &a = pixels[i];
    const b2Vec2 b = pixels[(i + 1) % vertexCount];
    C2D_DrawLine(a.x, a.y, lineColor, b.x, b.y, lineColor, 1.0f, 0.0f);
  }
}

void drawTimeBar() {
  float centerX = BOTTOM_SCREEN_WIDTH / 2.0f;

  float barWidth = BOTTOM_SCREEN_WIDTH * 0.25f;
  float barHeight = 10.0f;
  float barY = 50.0f;

  float leftBarX = centerX - barWidth;
  float rightBarX = centerX;

  float remaining = levelTimer.getRemainingTime();
  float ratio = remaining / initialTime;

  if (ratio < 0.0f)
    ratio = 0.0f;

  if (ratio > 1.0f)
    ratio = 1.0f;

  float currentWidth = barWidth * ratio;

  // Fondos
  C2D_DrawRectSolid(leftBarX, barY, 0.0f, barWidth, barHeight,
                    C2D_Color32(60, 60, 60, 255));
  C2D_DrawRectSolid(rightBarX, barY, 0.0f, barWidth, barHeight,
                    C2D_Color32(60, 60, 60, 255));

  // Barra izquierda:
  C2D_DrawRectSolid(leftBarX + (barWidth - currentWidth), barY, 0.0f,
                    currentWidth, barHeight, C2D_Color32(255, 127, 0, 255));

  // Barra derecha:
  C2D_DrawRectSolid(rightBarX, barY, 0.0f, currentWidth, barHeight,
                    C2D_Color32(255, 127, 0, 255));

  float hourGlassX = centerX;
  float hourGlassY = barY + barHeight / 2.0f;

  C2D_DrawImageAt(hourGlass, hourGlassX - 9.0f, hourGlassY - 9.0f, 0.0f, NULL,
                  1.0f, 1.0f);

  C2D_DrawImageAt(hourGlassBorder, hourGlassX - 9.0f, hourGlassY - 9.0f, 0.0f,
                  NULL, 1.0f, 1.0f);
}

void bottomDebugDraw() {
  C2D_DrawText(&debugLabel, C2D_WithColor, 80.0f, 80.0f, 0.0f, 0.3f, 0.3f,
               C2D_Color32(255, 255, 255, 255));
}

void levelDraw() {
  C2D_TargetClear(top, C2D_Color32(20, 20, 40, 255));
  C2D_SceneBegin(top);

  if (paused) {
    pauseDraw();
    return;
  }

  for (Block *block : blockList) {
    if (level.tiles[block->row][block->col] != TILE_EMPTY) {
      C2D_DrawImageAt(
          getAtlasTexture(atlas_dungeon, level.tiles[block->row][block->col]),
          block->col * TILE_SIZE + OFFSET_X, block->row * TILE_SIZE + OFFSET_Y,
          0.0f, NULL, 1.0f, 1.0f);
    }
  }

  draw_sprite(purpleWizard.entity.entity_animation.object,
              purpleWizard.entity.entity_animation
                  .animation_map[purpleWizard.entity.entity_animation
                                     .sprite_info.currentAnimationType]);
  draw_sprite(yellowWizard.entity.entity_animation.object,
              yellowWizard.entity.entity_animation
                  .animation_map[yellowWizard.entity.entity_animation
                                     .sprite_info.currentAnimationType]);
  draw_sprite(purpleWizard.staff.entity.entity_animation.object,
              purpleWizard.staff.entity.entity_animation
                  .animation_map[purpleWizard.staff.entity.entity_animation
                                     .sprite_info.currentAnimationType]);
  draw_sprite(yellowWizard.staff.entity.entity_animation.object,
              yellowWizard.staff.entity.entity_animation
                  .animation_map[yellowWizard.staff.entity.entity_animation
                                     .sprite_info.currentAnimationType]);

  if (DEBUG_RAYCAST) {
    for (size_t i = 0; i < CIRCLE_STEPS; i++) {
      C2D_DrawLine(metersToPixels(segments.at(i).p1.x),
                   metersToPixels(segments.at(i).p1.y),
                   C2D_Color32f(1.0f, 1.0f, 1.0f, 0.2f),
                   metersToPixels(segments.at(i).p2.x),
                   metersToPixels(segments.at(i).p2.y),
                   C2D_Color32f(1.0f, 1.0f, 1.0f, 0.2f), 1.0f, 0.0f);
    }
  }

  fooDrawInstance.SetFlags(b2Draw::e_shapeBit);
  if (showDebug) {
    world->DebugDraw();
  }

  C2D_Flush();

  // Draw on bottom:
  C2D_TargetClear(bottom, C2D_Color32(20, 20, 40, 255));
  C2D_SceneBegin(bottom);

  // Barra tiempo
  drawTimeBar();

  // Textos de nivel y reintentos

  C2D_DrawText(&levelLabel, C2D_WithColor, 10, 10, 0.0f, 1.0f, 1.0f,
               C2D_Color32(230, 230, 230, 255));

  C2D_DrawText(&retriesLabel, C2D_WithColor, 300, 10, 0.0f, 1.0f, 1.0f,
               C2D_Color32(230, 230, 230, 255));

  bottomDebugDraw();

  C2D_Flush();
}

void rotate_staff() {
  purple_desired_angle = atan2f(yellowWizard.body->GetPosition().y -
                                    purpleWizard.body->GetPosition().y,
                                yellowWizard.body->GetPosition().x -
                                    purpleWizard.body->GetPosition().x) +
                         M_PI / 2;

  yellow_desired_angle = atan2f(purpleWizard.body->GetPosition().y -
                                    yellowWizard.body->GetPosition().y,
                                purpleWizard.body->GetPosition().x -
                                    yellowWizard.body->GetPosition().x) +
                         M_PI / 2;

  // I do not get why cosf is taking "y" coord instead of "x" one
  purpleWizard.staff.staff_position.offset_y =
      -cosf(purple_desired_angle) * STAFF_PIVOT_LENGTH;
  purpleWizard.staff.staff_position.offset_x =
      sinf(purple_desired_angle) * STAFF_PIVOT_LENGTH;
  yellowWizard.staff.staff_position.offset_y =
      -cosf(yellow_desired_angle) * STAFF_PIVOT_LENGTH;
  yellowWizard.staff.staff_position.offset_x =
      sinf(yellow_desired_angle) * STAFF_PIVOT_LENGTH;
}

void reset_staff() {
  purple_desired_angle = 0.0f;
  yellow_desired_angle = 0.0f;
}

LevelClass::LevelClass(ISubject &subject) : subject_(subject) {
  subject.Subscribe(WIN, this);
  subject.Subscribe(PUASE, this);
  subject.Subscribe(DEATH, this);
  subject.Subscribe(DEBUG, this);
  subject.Subscribe(WIZARD_DETECTED, this);
  subject.Subscribe(WIZARD_UNDETECTED, this);

  subject.Subscribe(PUASE, &levelTimer);
}

void LevelClass::Update(EventType event, void *callback) {
  switch (event) {
  case WIN:
    won = true;
    levelCleanup();
    // restartLevel(top, bottom);
    break;
  case PUASE:
    paused = !paused;
    break;
  case DEATH:
    retries++;
    restartLevel(top, bottom);
    break;
  case DEBUG:
    showDebug = !showDebug;
    break;
  case WIZARD_DETECTED:
    rotate_staff();

    snprintf(
        debug_buffer, sizeof(debug_buffer), "Offset_Y: %.3f | Offset_X: %.3f",
        cosf(purple_desired_angle) * 2.0f, sinf(purple_desired_angle) * 2.0f);
    break;
  case WIZARD_UNDETECTED:
    reset_staff();
    purpleWizard.staff.staff_position.offset_x = .0f;
    yellowWizard.staff.staff_position.offset_y = .0f;
    break;
  default:
    break;
  }
}

void restartLevel(C3D_RenderTarget *targetTop, C3D_RenderTarget *targetBottom) {
  levelCleanup();
  levelInit(targetTop, targetBottom);
}
