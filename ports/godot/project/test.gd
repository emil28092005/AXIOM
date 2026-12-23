extends SceneTree

const Transit = preload("res://transit.gd")

func _initialize():
    var game = Transit.new()
    if not game.failure.is_empty():
        push_error(game.failure)
        quit(1)
        return
    var initial: PackedByteArray = game.world.checkpoint()
    var ids: PackedInt32Array = game.state.ids
    print("Initial sample: ", game.state.count, " sites, ", game.state.ordered, " ordered")
    game.aim_at(Vector2(.1,.1))
    for j in 35:
        game.update()
    game.retry()
    if game.world.checkpoint() != initial:
        push_error("roundtrip failed")
        quit(1)
        return
    for stage in 3:
        game.aim_at(game.GATES[stage])
        game.set_control(stage)
        for k in 1700:
            game.update()
            if k % 150 == 0:
                print("trial ",stage+1," tick ", k, "  T ",game.state.temperature, "  ordered ",game.state.ordered, "  dense ",game.state.dense, "  largest ",game.state.largest," delta ",game.center().distance_to(game.GATES[stage]))
            if not game.failure.is_empty() or ids != game.state.ids:
                push_error("failed or changed population " + game.failure)
                quit(1)
                return
            if game.goal != stage or game.won:
                print("Gate ",stage+1," reached at ",game.time_ps," ps")
                break
        if game.goal == stage and not game.won:
            push_error("gate %d is not reachable" % (stage+1))
            quit(1)
            return
    if not game.won:
        quit(1)
        return
    game.retry()
    if game.goal != 2 or game.won:
        quit(1)
        return
    for kind in range(1,4):
        if not game.world.create_sample(kind, 0, 8 if kind == 3 else 192, 1753) or not game.world.advance(80):
            quit(1)
            return
    print("GDExtension: three playable gates with identical IDs, state restore, four models OK")
    quit(0)
