#include "physics.h"
#include "box2d/b2_body.h"
#include "box2d/b2_collision.h"
#include "box2d/b2_common.h"
#include "box2d/b2_contact.h"
#include "box2d/b2_fixture.h"
#include "enum.h"
#include "game_structs.h"
#include "objects.h"
#include <cstdint>
#include <inttypes.h>
#include <iostream>
#include <math.h>
#include <memory>

std::unique_ptr<b2World> world = NULL;
ContactListener contactListener;
float timeStep = 1.0f / 60.0f;
b2Fixture *fixture_a;
b2Fixture *fixture_b;

enum _entityCategory {
  WIZARD_BITS_ = 0x0001,
  WIZARD_FOOT_BITS_ = 0x0002,
  STAFF_BITS_ = 0x0004,
  GROUND_BITS_ = 0x0008,
};

float pixelsToMeters(float pixels) { return pixels / PIXELS_PER_METER; }

float metersToPixels(float meters) { return meters * PIXELS_PER_METER; }

std::unique_ptr<b2World> createWorld(b2Vec2 gravity) {
  return std::make_unique<b2World>(gravity);
}

void loadGroundBox(int pos_x, int pos_y, int width, int height, int offset_x,
                   int offset_y, const TileInfo *info) {
  b2BodyDef groundBodyDef;
  groundBodyDef.position.Set(pixelsToMeters((pos_x + width / 2) + offset_x),
                             pixelsToMeters((pos_y + height / 2) + offset_y));

  b2Body *groundBody = world->CreateBody(&groundBodyDef);
  b2PolygonShape groundBox;

  groundBox.SetAsBox(pixelsToMeters(width / 2.0f),
                     pixelsToMeters(height / 2.0f));
  b2FixtureDef fixtureDef;
  fixtureDef.density = 1.0f;
  fixtureDef.shape = &groundBox;
  fixtureDef.filter.categoryBits = GROUND_BITS_;
  fixtureDef.filter.maskBits = WIZARD_BITS_ | WIZARD_FOOT_BITS_;
  fixtureDef.userData.pointer = reinterpret_cast<uintptr_t>(info);

  groundBody->CreateFixture(&fixtureDef);
}

void loadTriangleBox(int pos_x, int pos_y, const Triangle &triangle,
                     int offset_x, int offset_y, const TileInfo *info) {
  b2BodyDef bodyDef;
  bodyDef.position.Set(pixelsToMeters(pos_x + offset_x),
                       pixelsToMeters(pos_y + offset_y));

  b2Body *body = world->CreateBody(&bodyDef);
  b2PolygonShape shape;

  b2Vec2 vertices[3];

  for (int i = 0; i < 3; i++) {
    vertices[i].Set(pixelsToMeters(triangle.vertices[i].x),
                    pixelsToMeters(triangle.vertices[i].y));
  }

  shape.Set(vertices, 3);

  b2FixtureDef fixtureDef;
  fixtureDef.density = 1.0f;
  fixtureDef.shape = &shape;
  fixtureDef.filter.categoryBits = GROUND_BITS_;
  fixtureDef.filter.maskBits = WIZARD_BITS_ | WIZARD_FOOT_BITS_;
  fixtureDef.userData.pointer = reinterpret_cast<uintptr_t>(info);

  body->CreateFixture(&fixtureDef);
}

void loadWizardFootSensor(float footSensorX, float footSensorY,
                          FootSensor *foot_sensor, b2PolygonShape *dynamicBox,
                          b2FixtureDef *fixtureDef, b2Body *body) {
  dynamicBox->SetAsBox(pixelsToMeters(footSensorX / 2),
                       pixelsToMeters(footSensorY / 2),
                       b2Vec2(pixelsToMeters(foot_sensor->offset_x),
                              pixelsToMeters(foot_sensor->offset_y)),
                       0);

  fixtureDef->isSensor = true;
  fixtureDef->userData.pointer =
      reinterpret_cast<uintptr_t>(&foot_sensor->entity);
  fixtureDef->filter.categoryBits = WIZARD_FOOT_BITS_;
  fixtureDef->filter.maskBits = GROUND_BITS_ | WIZARD_BITS_ | STAFF_BITS_;

  body->CreateFixture(fixtureDef);
}

void loadStaffHitbox(float staff_x, float staff_y, Staff *staff) {

  b2BodyDef bodyDef;
  bodyDef.type = b2_dynamicBody;
  bodyDef.fixedRotation = false;
  bodyDef.allowSleep = false;
  bodyDef.position.Set(pixelsToMeters(staff_x), pixelsToMeters(staff_y));
  staff->body = world->CreateBody(&bodyDef);
  b2Body *body = staff->body;

  b2PolygonShape dynamicBox;
  dynamicBox.SetAsBox(pixelsToMeters(staff->entity.body_properties.width / 2),
                      pixelsToMeters(staff->entity.body_properties.height / 2));

  b2FixtureDef fixtureDef;

  fixtureDef.density = 0.1f;
  fixtureDef.shape = &dynamicBox;
  fixtureDef.friction = .0f;
  fixtureDef.userData.pointer = reinterpret_cast<uintptr_t>(&staff->entity);
  fixtureDef.filter.categoryBits = STAFF_BITS_;
  fixtureDef.filter.maskBits = STAFF_BITS_;

  body->CreateFixture(&fixtureDef);
}

void loadWizardHitbox(float pos_x, float pos_y, Wizard *wizard) {

  b2BodyDef bodyDef;
  bodyDef.type = b2_dynamicBody;
  bodyDef.fixedRotation = true;
  bodyDef.allowSleep = false;
  bodyDef.position.Set(pixelsToMeters(pos_x), pixelsToMeters(pos_y));
  b2Body *body = world->CreateBody(&bodyDef);
  wizard->body = body;

  // WIZARD HITBOX
  b2PolygonShape dynamicBox;

  dynamicBox.SetAsBox(
      pixelsToMeters(wizard->entity.body_properties.width / 2),
      pixelsToMeters(wizard->entity.body_properties.height / 2));

  b2FixtureDef fixtureDef;
  fixtureDef.shape = &dynamicBox;
  fixtureDef.userData.pointer = reinterpret_cast<uintptr_t>(&wizard->entity);
  fixtureDef.density = 1.0f;
  fixtureDef.friction = 0.0f;
  fixtureDef.filter.categoryBits = WIZARD_BITS_;
  fixtureDef.filter.maskBits = WIZARD_BITS_ | GROUND_BITS_;

  body->CreateFixture(&fixtureDef);

  // Foot sensor

  loadWizardFootSensor(wizard->foot_sensor.entity.body_properties.width,
                       wizard->foot_sensor.entity.body_properties.height,
                       &wizard->foot_sensor, &dynamicBox, &fixtureDef, body);

  // STAFF

  float staff_x_pos = pos_x + wizard->staff.staff_position.offset_x;
  float staff_y_pos = pos_y + wizard->staff.staff_position.offset_y;

  loadStaffHitbox(staff_x_pos, staff_y_pos, &wizard->staff);
}

bool fixtureIsWizard(b2Fixture *fixture) {
  return fixture && fixture->GetFilterData().categoryBits == WIZARD_BITS_;
}

bool fixtureIsGround(b2Fixture *fixture) {
  return fixture && fixture->GetFilterData().categoryBits == GROUND_BITS_;
}

void oneWaySolver(b2Body *wizard_body, b2Fixture *tile_fixture,
                  Entity *wizard_entity, b2Contact *contact) {
  const TileInfo *tile =
      reinterpret_cast<const TileInfo *>(tile_fixture->GetUserData().pointer);
  if (!tile || !(tile->passableFrom & PASS_BOTTOM)) {
    return;
  }

  float tile_top = tile_fixture->GetAABB(0).lowerBound.y;
  float wizard_bottom =
      wizard_body->GetPosition().y +
      pixelsToMeters(wizard_entity->body_properties.height / 2);

  if (wizard_bottom > tile_top + 3.0f * b2_linearSlop) {
    contact->SetEnabled(false);
  }
}

void ghostCollitionSolver(b2Vec2 normal, b2Body *wizard_body,
                          b2WorldManifold worldManifold, b2Contact *contact) {
  if (b2Dot(normal, wizard_body->GetLinearVelocity()) >= 0.0f) {
    size_t size =
        (sizeof(worldManifold.points) / sizeof(*worldManifold.points));
    if (size > 1) {
      constexpr float overlap_slop = 4.0f * b2_linearSlop;
      float contact_area =
          (worldManifold.points[0] - worldManifold.points[1]).Length();

      if (contact_area < overlap_slop) {
        contact->SetEnabled(false);
      }
    }
  }
}

void preSolve(b2Contact *contact) {
  b2WorldManifold worldManifold;
  contact->GetWorldManifold(&worldManifold);
  b2Fixture *fixture_a = contact->GetFixtureA();
  b2Fixture *fixture_b = contact->GetFixtureB();
  b2Fixture *wizard_fixture, *other_fixture;

  b2Vec2 normal = worldManifold.normal;

  if (fixtureIsWizard(fixture_a)) {
    wizard_fixture = fixture_a;
    other_fixture = fixture_b;
  } else if (fixtureIsWizard(fixture_b)) {
    wizard_fixture = fixture_b;
    other_fixture = fixture_a;
    normal = -normal;
  } else
    return;

  Entity *entity =
      reinterpret_cast<Entity *>(wizard_fixture->GetUserData().pointer);
  b2Body *wizard_body = wizard_fixture->GetBody();

  if (fixtureIsGround(other_fixture)) {
    oneWaySolver(wizard_body, other_fixture, entity, contact);
  }

  ghostCollitionSolver(normal, wizard_body, worldManifold, contact);
}

void updatePhysics() { world->Step(timeStep, 6, 2); }

void checkFootSensor(Wizard *wizard, int delta) {
  wizard->num_foot_contacts += delta;
}

void manageSensorContact(uintptr_t data, bool beginContact) {
  Entity *entity = reinterpret_cast<Entity *>(data);
  if (entity != nullptr && entity->entity_type == WIZARD_FOOT_) {
    FootSensor *wizard_sensor = static_cast<FootSensor *>(entity->sub_struct);
    int delta = beginContact ? 1 : -1;
    checkFootSensor(wizard_sensor->wizard, delta);
  }
}

void ContactListener::BeginContact(b2Contact *contact) {
  fixture_a = contact->GetFixtureA();
  fixture_b = contact->GetFixtureB();
  uintptr_t data_A = fixture_a->GetUserData().pointer;
  uintptr_t data_B = fixture_b->GetUserData().pointer;

  manageSensorContact(data_A, true);
  manageSensorContact(data_B, true);
}

void ContactListener::PreSolve(b2Contact *contact,
                               const b2Manifold *oldManifold) {
  preSolve(contact);
}

void ContactListener::EndContact(b2Contact *contact) {
  uintptr_t data_A = contact->GetFixtureA()->GetUserData().pointer;
  uintptr_t data_B = contact->GetFixtureB()->GetUserData().pointer;
  manageSensorContact(data_A, false);
  manageSensorContact(data_B, false);
}

float RayCastCallback::ReportFixture(b2Fixture *fixture, const b2Vec2 &point,
                                     const b2Vec2 &normal, float fraction) {
  m_fixture = fixture;
  m_point = point;
  m_normal = normal;
  m_fraction = fraction;

  if (fixture->IsSensor()) {
    return -1;
  }

  return 0;
}

void Subject::victoryLogger() {
  if (fixture_a == nullptr || fixture_b == nullptr)
    return;

  Entity *entity_a =
      reinterpret_cast<Entity *>(fixture_a->GetUserData().pointer);
  Entity *entity_b =
      reinterpret_cast<Entity *>(fixture_b->GetUserData().pointer);

  if (entity_a != nullptr && entity_a->entity_type == STAFF_ &&
      entity_b != nullptr && entity_b->entity_type == STAFF_) {
    Notify(WIN, nullptr);
  }
}

void apply_gravity(float gravity_scale, b2Body *body) {
  body->SetGravityScale(gravity_scale);
}

PhysicsClass::PhysicsClass(ISubject &subject) : subject_(subject) {
  subject.Subscribe(MORE_GRAVITY, this);
  subject.Subscribe(RESET_GRAVITY, this);
}

void PhysicsClass::Update(EventType event, void *callback) {

  Entity *entity = static_cast<Entity *>(callback);
  if (entity->entity_type == WIZARD_) {
    Wizard *wizard = static_cast<Wizard *>(entity->sub_struct);
    switch (event) {
    case MORE_GRAVITY:
      apply_gravity(4.490f, wizard->body);
      break;
    case RESET_GRAVITY:
      apply_gravity(3.118f, wizard->body);
      break;
    default:
      break;
    }
  }
}
